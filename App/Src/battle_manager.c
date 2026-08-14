#include "battle_manager.h"

#include <string.h>
#include "app_config.h"
#include "battle_sensors.h"
#include "heading_hold.h"
#include "hwt101.h"
#include "main.h"
#include "motor_driver.h"
#include "sensor_driver.h"
#include "sensor_layout.h"

/*
 * F4 与 G474 的 PWM 通道/电机装配不同，不能把旧工程 go/back 的枚举名称直接当作机械方向。
 * 这里按最新整车反馈只标定登台业务：PLATFORM 是实际朝台沿，AWAY 是实际离开台沿。
 */
#if (CLIMB_PLATFORM_USE_GO != 0U)
#define CLIMB_PLATFORM_MOTION  MOTION_GO
#define CLIMB_AWAY_MOTION      MOTION_BACK
#else
#define CLIMB_PLATFORM_MOTION  MOTION_BACK
#define CLIMB_AWAY_MOTION      MOTION_GO
#endif

/*
 * 格斗机器人比赛非阻塞有限状态机
 * --------------------------------------------------------------------------
 * 主流程：BOOT 安全中位 → WAIT_START → 车尾朝 6 cm 垂直台沿倒车登台 → 台上左转 180° → PATROL_FORWARD。
 * 台上优先级固定为：FAULT/电机保护 > 重新登台 > 光电边缘退避 > Pi 目标动作 > 默认巡逻。
 * 所有时序都使用毫秒 tick，不调用 HAL_Delay()；每次循环只执行当前状态的一小步。
 */
BattleDebugState_t g_battle_debug;

/* 登台尝试的计时、当前命令速度和减速起点。 */
static uint32_t s_climb_attempt_start_tick_ms;
/* KEY1 独立去抖状态：只在完整按下并松开后触发一次。 */
static bool s_key_candidate_pressed;
static bool s_key_stable_pressed;
static bool s_key_press_seen;
static uint32_t s_key_candidate_since_ms;
/* 遮挡式启动条件的连续保持计时；默认比赛配置不使用。 */
static bool s_sensor_hold_active;
static uint32_t s_sensor_condition_since_ms;
static uint8_t s_climb_command_speed;
static uint8_t s_climb_decel_start_speed;
/* 边缘退避转向方向，以及 IMU 转角累计器。 */
static Motion_t s_escape_turn_motion;
static bool s_turn_use_imu;
static float s_turn_last_yaw_deg;
static float s_turn_accumulated_deg;
/* Pi 最近目标副本与“曾经接管”锁存，用于失联后禁止盲目前进。 */
static PiTargetState_t s_pi_target;
static bool s_pi_control_latched;

static float Battle_AbsFloat(float value)
{
  return (value < 0.0F) ? -value : value;
}

static float Battle_NormalizeYawStep(float delta_deg)
{
  /* 把跨越 -180/180° 边界的一步变化还原到最短有符号角度。 */
  if (delta_deg > 180.0F)
  {
    delta_deg -= 360.0F;
  }
  else if (delta_deg < -180.0F)
  {
    delta_deg += 360.0F;
  }
  return delta_deg;
}

static bool Battle_ReadKey1Pressed(void)
{
  /* KEY1 为上拉、低有效。 */
  return HAL_GPIO_ReadPin(KEY1_GPIO_Port, KEY1_Pin) == GPIO_PIN_RESET;
}

static void Battle_ResetKey(uint32_t now_ms)
{
  /* 进入 WAIT_START 时以当前真实电平复位，防止制造虚假按键边沿。 */
  const bool pressed = Battle_ReadKey1Pressed();
  s_key_candidate_pressed = pressed;
  s_key_stable_pressed = pressed;
  s_key_press_seen = pressed;
  s_key_candidate_since_ms = now_ms;
}

static bool Battle_KeyReleasedAfterPress(uint32_t now_ms)
{
  const bool pressed = Battle_ReadKey1Pressed();

  if (pressed != s_key_candidate_pressed)
  {
    /* 原始状态变化后重新开始去抖计时。 */
    s_key_candidate_pressed = pressed;
    s_key_candidate_since_ms = now_ms;
    return false;
  }
  if ((pressed == s_key_stable_pressed) ||
      ((uint32_t)(now_ms - s_key_candidate_since_ms) <
       BATTLE_KEY_DEBOUNCE_MS))
  {
    return false;
  }

  s_key_stable_pressed = pressed;
  if (pressed)
  {
    /* 稳定按下只锁存，避免按住不放时直接启动。 */
    s_key_press_seen = true;
    return false;
  }
  if (s_key_press_seen)
  {
    /* 只有稳定松开且此前见过稳定按下，才产生一次启动脉冲。 */
    s_key_press_seen = false;
    return true;
  }
  return false;
}

static void Battle_StartTurn(const ImuState_t *imu)
{
  /* IMU 有效则按累计 yaw 控制；否则从一开始就采用保守的定时转弯回退。 */
  s_turn_use_imu = (imu != NULL) && imu->valid;
  s_turn_last_yaw_deg = s_turn_use_imu ? imu->yaw_deg : 0.0F;
  s_turn_accumulated_deg = 0.0F;
  g_battle_debug.battle_phase = s_turn_use_imu ?
    BATTLE_PHASE_TURN_FAST : BATTLE_PHASE_TURN_TIMED_FALLBACK;
}

static float Battle_UpdateTurnProgress(const ImuState_t *imu)
{
  float step;

  if (!s_turn_use_imu || (imu == NULL) || !imu->valid)
  {
    /* 转弯途中 IMU 失效时立即降级为时间回退，不继续信任旧 yaw。 */
    s_turn_use_imu = false;
    g_battle_debug.battle_phase = BATTLE_PHASE_TURN_TIMED_FALLBACK;
    return 0.0F;
  }
  step = Battle_NormalizeYawStep(imu->yaw_deg - s_turn_last_yaw_deg);
  s_turn_last_yaw_deg = imu->yaw_deg;
  if (Battle_AbsFloat(step) <= BATTLE_TURN_IMU_MAX_STEP_DEG)
  {
    /* 丢弃单周期超过 45° 的不可信跳变，防止角度包错误提前结束转弯。 */
    s_turn_accumulated_deg += step;
  }
  return s_turn_accumulated_deg;
}

static void Battle_EnterState(BattleState_t state, uint32_t now_ms)
{
  const ImuState_t imu = Hwt101_GetState();

  /* 所有状态切换统一重置阶段、计时和可读命令，避免各 case 遗漏清理。 */
  g_battle_debug.battle_state = state;
  g_battle_debug.battle_phase = BATTLE_PHASE_NONE;
  g_battle_debug.state_enter_tick = now_ms;
  g_battle_debug.command_forward = 0;
  g_battle_debug.command_turn = 0;

  if (state != BATTLE_STATE_PATROL_FORWARD)
  {
    /* 航向保持只允许在巡逻/目标前进状态工作。 */
    HeadingHold_Stop();
  }
  if (state == BATTLE_STATE_WAIT_START)
  {
    /* 等待启动时清除两种启动方式的历史保持量。 */
    Battle_ResetKey(now_ms);
    s_sensor_hold_active = false;
    g_battle_debug.sensor_cover_elapsed_ms = 0U;
  }
  else if (state == BATTLE_STATE_CLIMB_ACCEL)
  {
    /* 每次重试都重新要求看见“双前管贴地→任一腾空”的完整沿。 */
    ++g_battle_debug.climb_attempt_count;
    s_climb_attempt_start_tick_ms = now_ms;
    s_climb_command_speed = 0U;
    BattleSensors_BeginClimbAttempt();
    g_battle_debug.climb_ground_armed = false;
  }
  else if (state == BATTLE_STATE_CLIMB_DECEL)
  {
    /* 从实际最近一次命令速度开始减速，避免速度台阶。 */
    s_climb_decel_start_speed = s_climb_command_speed;
  }
  else if (state == BATTLE_STATE_CLIMB_TURN_AROUND)
  {
    /* F4 的 turn_back() 固定左转 427 ms；默认禁用 IMU 以复现已验证的机械时序。 */
#if (CLIMB_TURN_USE_IMU != 0U)
    Battle_StartTurn(&imu);
#else
    Battle_StartTurn(NULL);
#endif
  }
  else if (state == BATTLE_STATE_ESCAPE_TURN)
  {
    /* 台上边缘退避仍可使用 IMU，失效时自动回退到 F4 的 365 ms 定时转弯。 */
    Battle_StartTurn(&imu);
  }
  else if (state == BATTLE_STATE_PATROL_FORWARD)
  {
    /* 每次从退避/登台重新进入巡逻，都重建相对航向零点。 */
    HeadingHold_Start(now_ms);
  }
  else if (state == BATTLE_STATE_FAULT)
  {
    /* FAULT 入口立即停车，后续 Process 每轮仍重复停车。 */
    Chassis_Stop();
  }
}

static bool Battle_Command(Motion_t motion, uint8_t speed, uint32_t now_ms)
{
  bool accepted;

  if ((motion == MOTION_STOP) || (speed == 0U))
  {
    /* STOP 或零速度统一处理为四路中位，不把零速方向记录成有效动作。 */
    Chassis_Stop();
    g_battle_debug.command_forward = 0;
    g_battle_debug.command_turn = 0;
    return true;
  }
  accepted = Chassis_CommandLegacy(motion, speed, now_ms);
  /*
   * command_forward/turn 是抽象调试量：前进为正、后退为负、左转为正、右转为负。
   * 它们不直接参与控制，只用于 Watch 判断状态机最后请求了什么。
   */
  if (motion == MOTION_GO)
  {
    g_battle_debug.command_forward = (int16_t)speed;
    g_battle_debug.command_turn = 0;
  }
  else if (motion == MOTION_BACK)
  {
    g_battle_debug.command_forward = -(int16_t)speed;
    g_battle_debug.command_turn = 0;
  }
  else
  {
    g_battle_debug.command_forward = 0;
    g_battle_debug.command_turn = (motion == MOTION_LEFT) ?
      (int16_t)speed : -(int16_t)speed;
  }
  return accepted;
}

static void Battle_UpdateDebugInputs(uint32_t now_ms)
{
  const SensorSnapshot_t sensors = Sensor_GetSnapshot();
  const ImuState_t imu = Hwt101_GetState();
  const PiTargetState_t pi = PiTargetProtocol_GetState();
  const HeadingHoldState_t heading = HeadingHold_GetState();

  /* 在状态机 switch 前一次性快照全部输入，便于单步时看到同一周期的数据。 */
  g_battle_debug.stable_sensor_mask = sensors.stable_detected_mask;
  g_battle_debug.front_left_ground =
    (sensors.stable_detected_mask & SENSOR_MASK_FRONT_LEFT_45) != 0U;
  g_battle_debug.front_right_ground =
    (sensors.stable_detected_mask & SENSOR_MASK_FRONT_RIGHT_45) != 0U;
  g_battle_debug.climb_ground_armed = Battle_IsClimbGroundArmed();
  g_battle_debug.imu_valid = imu.valid;
  g_battle_debug.yaw_deg = imu.yaw_deg;
  g_battle_debug.yaw_rate_dps = imu.yaw_rate_dps;
  g_battle_debug.heading_hold_enabled = heading.enabled;
  g_battle_debug.heading_relative_deg = heading.relative_heading_deg;
  g_battle_debug.heading_error_deg = heading.heading_error_deg;
  g_battle_debug.heading_yaw_rate_filtered = heading.yaw_rate_filtered_dps;
  g_battle_debug.heading_turn_correction = heading.turn_correction;
  g_battle_debug.pi_frame_fresh = pi.frame_fresh;
  g_battle_debug.pi_target_valid = pi.target_valid;
  g_battle_debug.pi_target_stable = pi.target_stable;
  g_battle_debug.pi_target = pi.target;
  g_battle_debug.pi_bearing_deg = pi.bearing_deg;
  g_battle_debug.pi_distance_mm = pi.distance_mm;
  g_battle_debug.pi_confidence = pi.confidence;
  g_battle_debug.climb_elapsed_ms =
    ((g_battle_debug.battle_state == BATTLE_STATE_CLIMB_ACCEL) ||
     (g_battle_debug.battle_state == BATTLE_STATE_CLIMB_RUN)) ?
    (uint32_t)(now_ms - s_climb_attempt_start_tick_ms) : 0U;
  /* 目标语义每周期更新，但只有 PATROL_FORWARD 且边缘安全时才真正下发电机。 */
  Battle_HandlePiTarget(&pi);
}

static bool Battle_CommandPiTarget(uint32_t now_ms)
{
  /* 返回 true 表示 Pi 本周期拥有命令；NONE 返回 false，让默认巡逻接管。 */
  switch (g_battle_debug.pi_action)
  {
    case BATTLE_PI_ACTION_TURN_LEFT:
      /* 偏差绝对值大于 30° 用快速转向，接近目标后降速防止越过中心线。 */
      return Battle_Command(MOTION_LEFT,
                            (Battle_AbsFloat((float)s_pi_target.bearing_deg) >=
                             (float)PI_TARGET_TURN_FAST_THRESHOLD_DEG) ?
                            PI_TARGET_TURN_FAST_SPEED :
                            PI_TARGET_TURN_SLOW_SPEED,
                            now_ms);

    case BATTLE_PI_ACTION_TURN_RIGHT:
      return Battle_Command(MOTION_RIGHT,
                            (Battle_AbsFloat((float)s_pi_target.bearing_deg) >=
                             (float)PI_TARGET_TURN_FAST_THRESHOLD_DEG) ?
                            PI_TARGET_TURN_FAST_SPEED :
                            PI_TARGET_TURN_SLOW_SPEED,
                            now_ms);

    case BATTLE_PI_ACTION_PUSH:
      /* PUSH 只可能由 stable=true 且落入 ±8° 门限的目标产生。 */
      return Battle_Command(MOTION_GO, PI_TARGET_PUSH_SPEED, now_ms);

    case BATTLE_PI_ACTION_AVOID_LEFT:
      /* AVOID 的方向已经在 Battle_HandlePiTarget() 中取成远离目标的一侧。 */
      return Battle_Command(MOTION_LEFT, PI_TARGET_AVOID_SPEED, now_ms);

    case BATTLE_PI_ACTION_AVOID_RIGHT:
      return Battle_Command(MOTION_RIGHT, PI_TARGET_AVOID_SPEED, now_ms);

    case BATTLE_PI_ACTION_HOLD:
      /* 已对准但 Pi 尚未确认可撞，或目标链路刚丢失：必须停车等待。 */
      return Battle_Command(MOTION_STOP, 0U, now_ms);

    case BATTLE_PI_ACTION_NONE:
    default:
      return false;
  }
}

static bool Battle_CheckSensorCoverStart(uint32_t now_ms)
{
  const bool condition =
    (g_battle_debug.stable_sensor_mask & START_SENSOR_REQUIRED_MASK) ==
    START_SENSOR_REQUIRED_MASK;

  /* required mask 中每一位都必须连续成立 100 ms；任一位松开立即重新计时。 */
  g_battle_debug.sensor_cover_condition = condition;
  if (!condition)
  {
    s_sensor_hold_active = false;
    g_battle_debug.sensor_cover_elapsed_ms = 0U;
    return false;
  }
  if (!s_sensor_hold_active)
  {
    s_sensor_hold_active = true;
    s_sensor_condition_since_ms = now_ms;
  }
  g_battle_debug.sensor_cover_elapsed_ms =
    (uint32_t)(now_ms - s_sensor_condition_since_ms);
  return g_battle_debug.sensor_cover_elapsed_ms >= START_SENSOR_HOLD_MS;
}

static bool Battle_ProcessTurn(Motion_t motion,
                               float target_deg,
                               float slowdown_deg,
                               float tolerance_deg,
                               uint8_t fast_speed,
                               uint8_t slow_speed,
                               uint32_t fallback_ms,
                               uint32_t timeout_ms,
                               uint32_t now_ms)
{
  const ImuState_t imu = Hwt101_GetState();
  const uint32_t elapsed_ms =
    (uint32_t)(now_ms - g_battle_debug.state_enter_tick);
  const float signed_progress = Battle_UpdateTurnProgress(&imu);
  /* 累计 yaw 的符号按实际命令方向归一化，使 progress 增大始终表示接近目标角度。 */
  const float progress = (motion == MOTION_LEFT) ?
    signed_progress : -signed_progress;
  uint8_t speed = fast_speed;

  if (s_turn_use_imu)
  {
    /* 提前 tolerance_deg 停止，为机械惯性预留余量。 */
    if (progress >= (target_deg - tolerance_deg))
    {
      Battle_Command(MOTION_STOP, 0U, now_ms);
      return true;
    }
    if (progress >= slowdown_deg)
    {
      /* 接近目标角时降低速度，减少过冲。 */
      speed = slow_speed;
      g_battle_debug.battle_phase = BATTLE_PHASE_TURN_SLOW;
    }
    else
    {
      g_battle_debug.battle_phase = BATTLE_PHASE_TURN_FAST;
    }
  }
  else if (elapsed_ms >= fallback_ms)
  {
    /* 无 IMU 时只按台架标定时间转弯，时间到即停车。 */
    Battle_Command(MOTION_STOP, 0U, now_ms);
    return true;
  }

  if (elapsed_ms >= timeout_ms)
  {
    /* 独立硬超时防止 IMU 符号/机械卡滞让转弯无限持续。 */
    Battle_Command(MOTION_STOP, 0U, now_ms);
    return true;
  }
  return Battle_Command(motion, speed, now_ms);
}

void BattleManager_Init(uint32_t now_ms)
{
  /* 清空所有可观测状态和内部锁存；初始化后仍需等待 Motor_IsReady()。 */
  memset(&g_battle_debug, 0, sizeof(g_battle_debug));
  g_battle_debug.start_mode = (uint8_t)ROBOT_START_MODE;
  s_climb_attempt_start_tick_ms = now_ms;
  s_climb_command_speed = 0U;
  s_climb_decel_start_speed = 0U;
  s_sensor_hold_active = false;
  s_escape_turn_motion = MOTION_LEFT;
  memset(&s_pi_target, 0, sizeof(s_pi_target));
  s_pi_control_latched = false;
  HeadingHold_Init(now_ms);
  Battle_EnterState(BATTLE_STATE_BOOT, now_ms);
}

void BattleManager_Process(uint32_t now_ms)
{
  const uint32_t elapsed_ms =
    (uint32_t)(now_ms - g_battle_debug.state_enter_tick);

  Battle_UpdateDebugInputs(now_ms);
  switch (g_battle_debug.battle_state)
  {
    case BATTLE_STATE_BOOT:
      /* 上电阶段反复停车；电调安全中位满 2 s 后才允许进入待启动。 */
      Chassis_Stop();
      if (Motor_IsReady())
      {
        Battle_EnterState(BATTLE_STATE_WAIT_START, now_ms);
      }
      break;

    case BATTLE_STATE_WAIT_START:
    {
      /* 无论选择哪种启动源，等待期间都持续四轮中位。 */
      const bool sensor_start = Battle_CheckSensorCoverStart(now_ms);
      Chassis_Stop();
      if (((ROBOT_START_MODE == ROBOT_START_MODE_KEY) &&
           Battle_KeyReleasedAfterPress(now_ms)) ||
          ((ROBOT_START_MODE == ROBOT_START_MODE_SENSOR_COVER) &&
           sensor_start))
      {
        /* 启动只触发一次；此时车尾朝 6 cm 垂直台沿，随后倒车冲上擂台。 */
        g_battle_debug.start_triggered = true;
        Battle_EnterState(BATTLE_STATE_CLIMB_ACCEL, now_ms);
      }
      break;
    }

    case BATTLE_STATE_CLIMB_ACCEL:
    {
      /* 阶梯加速：每 50 ms 增加 4 个旧速度单位，降低冲击台沿时的机械冲击。 */
      uint32_t speed = (elapsed_ms / CLIMB_ACCEL_STEP_MS) *
        CLIMB_ACCEL_STEP_SPEED;
      if (Battle_IsClimbComplete())
      {
        /* 即使尚未到目标速度，只要真实发生贴地→腾空沿就开始减速。 */
        Battle_EnterState(BATTLE_STATE_CLIMB_DECEL, now_ms);
        break;
      }
      if (speed >= CLIMB_ACCEL_TARGET_SPEED)
      {
        speed = CLIMB_ACCEL_TARGET_SPEED;
        /* 按当前 G474 实车标定向台沿运动；机械效果仍是车尾先冲上台面。 */
        if (!Battle_Command(CLIMB_PLATFORM_MOTION, (uint8_t)speed, now_ms))
        {
          Battle_EnterState(BATTLE_STATE_FAULT, now_ms);
        }
        else
        {
          s_climb_command_speed = (uint8_t)speed;
          Battle_EnterState(BATTLE_STATE_CLIMB_RUN, now_ms);
        }
        break;
      }
      if (!Battle_Command(CLIMB_PLATFORM_MOTION, (uint8_t)speed, now_ms))
      {
        Battle_EnterState(BATTLE_STATE_FAULT, now_ms);
      }
      else
      {
        s_climb_command_speed = (uint8_t)speed;
      }
      break;
    }

    case BATTLE_STATE_CLIMB_RUN:
      /* 目标速度恒速倒车，持续检测登台沿和单次尝试 3 s 超时。 */
      if (Battle_IsClimbComplete())
      {
        Battle_EnterState(BATTLE_STATE_CLIMB_DECEL, now_ms);
      }
      else if ((uint32_t)(now_ms - s_climb_attempt_start_tick_ms) >=
               CLIMB_ATTEMPT_TIMEOUT_MS)
      {
        /* 未登台时短暂向前离开台沿，再重新建立完整传感器沿。 */
        Battle_EnterState(BATTLE_STATE_CLIMB_RETRY_AWAY, now_ms);
      }
      else if (!Battle_Command(CLIMB_PLATFORM_MOTION,
                               CLIMB_ACCEL_TARGET_SPEED,
                               now_ms))
      {
        Battle_EnterState(BATTLE_STATE_FAULT, now_ms);
      }
      else
      {
        s_climb_command_speed = CLIMB_ACCEL_TARGET_SPEED;
      }
      break;

    case BATTLE_STATE_CLIMB_RETRY_AWAY:
      /* 超时后沿与登台相反的实际方向离开台沿 1 s，再从 0 重新加速。 */
      if (elapsed_ms >= CLIMB_RETRY_AWAY_MS)
      {
        Battle_EnterState(BATTLE_STATE_CLIMB_ACCEL, now_ms);
      }
      else if (!Battle_Command(CLIMB_AWAY_MOTION,
                               CLIMB_RETRY_AWAY_SPEED,
                               now_ms))
      {
        Battle_EnterState(BATTLE_STATE_FAULT, now_ms);
      }
      break;

    case BATTLE_STATE_CLIMB_DECEL:
    {
      /* 检测到登台沿后仍沿实际朝台方向平滑减速，避免突然中位造成滑落。 */
      const uint32_t reduction = (elapsed_ms / CLIMB_DECEL_STEP_MS) *
        CLIMB_DECEL_STEP_SPEED;
      uint32_t speed;

      if (s_climb_decel_start_speed <= CLIMB_DECEL_END_SPEED)
      {
        /* 极低速进入该状态时无需再执行减速阶梯。 */
        Battle_Command(MOTION_STOP, 0U, now_ms);
        Battle_EnterState(BATTLE_STATE_CLIMB_SETTLE, now_ms);
        break;
      }
      speed = (reduction >= (uint32_t)(s_climb_decel_start_speed -
        CLIMB_DECEL_END_SPEED)) ? CLIMB_DECEL_END_SPEED :
        ((uint32_t)s_climb_decel_start_speed - reduction);
      if (!Battle_Command(CLIMB_PLATFORM_MOTION, (uint8_t)speed, now_ms))
      {
        Battle_EnterState(BATTLE_STATE_FAULT, now_ms);
      }
      else if (speed <= CLIMB_DECEL_END_SPEED)
      {
        Battle_EnterState(BATTLE_STATE_CLIMB_SETTLE, now_ms);
      }
      break;
    }

    case BATTLE_STATE_CLIMB_SETTLE:
      /* 登台完成后停车稳定 100 ms，消除机械晃动再开始台上决策。 */
      Chassis_Stop();
      if (elapsed_ms >= CLIMB_SETTLE_MS)
      {
#if (CLIMB_TURN_AROUND_ENABLE != 0U)
        /* 倒车登台后车头仍朝台外，按 F4 turn_back() 左转约 180°。 */
        Battle_EnterState(BATTLE_STATE_CLIMB_TURN_AROUND, now_ms);
#else
        /* 仅供未来改变机械朝向时使用；当前车尾朝台沿的配置不得关闭转身。 */
        Battle_EnterState(BATTLE_STATE_PATROL_FORWARD, now_ms);
#endif
      }
      break;

    case BATTLE_STATE_CLIMB_TURN_AROUND:
      /* 对照 F4 turn_back()：MOTION_LEFT、speed 30、无 IMU时持续 427 ms。 */
      if (Battle_ProcessTurn(MOTION_LEFT,
                             CLIMB_TURN_TARGET_DEG,
                             CLIMB_TURN_SLOWDOWN_DEG,
                             CLIMB_TURN_TOLERANCE_DEG,
                             CLIMB_TURN_FAST_SPEED,
                             CLIMB_TURN_SLOW_SPEED,
                             CLIMB_TURN_FALLBACK_MS,
                             CLIMB_TURN_TIMEOUT_MS,
                             now_ms))
      {
        if ((g_battle_debug.command_turn == 0) &&
            (g_battle_debug.command_forward == 0))
        {
          Battle_EnterState(BATTLE_STATE_PATROL_FORWARD, now_ms);
        }
      }
      else
      {
        Battle_EnterState(BATTLE_STATE_FAULT, now_ms);
      }
      break;

    case BATTLE_STATE_PATROL_FORWARD:
    {
      const bool left_danger = Battle_IsLeftDanger();
      const bool right_danger = Battle_IsRightDanger();
      const ImuState_t imu = Hwt101_GetState();
      /*
       * 台上安全优先级：独立掉台判据 > IN4/IN5 边缘 > Pi 目标 > 默认前进。
       * 因此即使 Pi 正在发送 PUSH，只要任一前管腾空，也会先执行边缘退避。
       */
      if (Battle_IsReclimbRequired())
      {
        Battle_EnterState(BATTLE_STATE_RECLIMB, now_ms);
      }
      else if (left_danger || right_danger)
      {
        if (left_danger && !right_danger)
        {
          /* 左侧腾空：先后退，随后向右转离开危险侧。 */
          s_escape_turn_motion = MOTION_RIGHT;
        }
        else if (right_danger && !left_danger)
        {
          /* 右侧腾空：先后退，随后向左转离开危险侧。 */
          s_escape_turn_motion = MOTION_LEFT;
        }
        else
        {
          /* 两侧同时腾空时使用显式配置方向，避免无定义摆动。 */
          s_escape_turn_motion = (BATTLE_ESCAPE_BOTH_TURN_LEFT != 0U) ?
            MOTION_LEFT : MOTION_RIGHT;
        }
        Battle_EnterState(BATTLE_STATE_ESCAPE_BACK, now_ms);
      }
      else if (Battle_CommandPiTarget(now_ms))
      {
        /* Pi 目标控制已接管本周期；边缘危险仍在它之前拥有最高优先级。 */
      }
      else if (!HeadingHold_CommandForward(PATROL_FORWARD_SPEED, &imu, now_ms))
      {
        /* 没有可执行 Pi 目标时，按默认速度巡逻；电机拒绝则进入 FAULT。 */
        Battle_EnterState(BATTLE_STATE_FAULT, now_ms);
      }
      else
      {
        const HeadingHoldState_t heading = HeadingHold_GetState();
        g_battle_debug.command_forward = PATROL_FORWARD_SPEED;
        g_battle_debug.command_turn = (int16_t)heading.turn_correction;
      }
      break;
    }

    case BATTLE_STATE_ESCAPE_BACK:
      /* 边缘触发后先直线后退 500 ms，给前轮留下转向空间。 */
      if (elapsed_ms >= ESCAPE_BACK_MS)
      {
        Battle_EnterState(BATTLE_STATE_ESCAPE_TURN, now_ms);
      }
      else if (!Battle_Command(MOTION_BACK, ESCAPE_BACK_SPEED, now_ms))
      {
        Battle_EnterState(BATTLE_STATE_FAULT, now_ms);
      }
      break;

    case BATTLE_STATE_ESCAPE_TURN:
      /* 再按危险侧相反方向转约 90°；IMU 无效时使用定时回退。 */
      if (Battle_ProcessTurn(s_escape_turn_motion,
                             ESCAPE_TURN_TARGET_DEG,
                             ESCAPE_TURN_SLOWDOWN_DEG,
                             ESCAPE_TURN_TOLERANCE_DEG,
                             ESCAPE_TURN_FAST_SPEED,
                             ESCAPE_TURN_SLOW_SPEED,
                             ESCAPE_TURN_FALLBACK_MS,
                             ESCAPE_TURN_TIMEOUT_MS,
                             now_ms))
      {
        if ((g_battle_debug.command_turn == 0) &&
            (g_battle_debug.command_forward == 0))
        {
          Battle_EnterState(BATTLE_STATE_PATROL_FORWARD, now_ms);
        }
      }
      else
      {
        Battle_EnterState(BATTLE_STATE_FAULT, now_ms);
      }
      break;

    case BATTLE_STATE_RECLIMB:
      /* 预留给未来独立掉台传感器：低速接近台沿后重新进入登台加速。 */
      if (elapsed_ms >= RECLIMB_APPROACH_MS)
      {
        Battle_EnterState(BATTLE_STATE_CLIMB_ACCEL, now_ms);
      }
      else if (!Battle_Command(MOTION_GO, RECLIMB_APPROACH_SPEED, now_ms))
      {
        Battle_EnterState(BATTLE_STATE_FAULT, now_ms);
      }
      break;

    case BATTLE_STATE_FAULT:
    default:
      /* 未知枚举也按 FAULT 处理，绝不保留上一周期 PWM。 */
      Chassis_Stop();
      break;
  }
}

void BattleManager_ForceFault(uint32_t now_ms)
{
  /* 只在首次进入时更新时间戳；之后每轮仍重复停车。 */
  if (g_battle_debug.battle_state != BATTLE_STATE_FAULT)
  {
    Battle_EnterState(BATTLE_STATE_FAULT, now_ms);
  }
  Chassis_Stop();
}

void Battle_HandlePiTarget(const PiTargetState_t *target)
{
  /* 可推类别与必须避让类别分开判断，未知枚举最终进入 HOLD。 */
  const bool actionable_type = (target != NULL) &&
    ((target->target == PI_TARGET_OPPONENT) ||
     (target->target == PI_TARGET_SCORE));
  const bool avoid_type = (target != NULL) &&
    ((target->target == PI_TARGET_AVOID) ||
     (target->target == PI_TARGET_OBSTACLE));

  if (target == NULL)
  {
    /* NULL 仅表示调用接口无输入，完全清除 Pi 接管历史。 */
    memset(&s_pi_target, 0, sizeof(s_pi_target));
    s_pi_control_latched = false;
    g_battle_debug.pi_action = BATTLE_PI_ACTION_NONE;
    g_battle_debug.pi_control_latched = false;
    return;
  }

  /* 保存完整副本，执行动作时使用与本次语义判断完全相同的数据。 */
  s_pi_target = *target;
  if (!target->frame_fresh)
  {
    /* 曾经接管过目标后若串口超时，不允许自动恢复成盲目前进。 */
    g_battle_debug.pi_action = s_pi_control_latched ?
      BATTLE_PI_ACTION_HOLD : BATTLE_PI_ACTION_NONE;
    g_battle_debug.pi_control_latched = s_pi_control_latched;
    return;
  }

  if (!target->target_valid)
  {
    /*
     * 新鲜的 TARGET_NONE 是 Pi 明确声明“当前没有候选”，允许释放接管并恢复默认巡逻；
     * 它与串口超时不同，超时在上一个分支中会在曾经接管后保持停车。
     */
    s_pi_control_latched = false;
    g_battle_debug.pi_action = BATTLE_PI_ACTION_NONE;
    g_battle_debug.pi_control_latched = false;
    return;
  }

  if (avoid_type && target->bearing_valid)
  {
    /*
     * 禁撞 Tag/障碍永远不要求 stable 和 distance：只要方位有效就向相反方向转开。
     * REP-103/本协议约定 bearing 左正右负，因此目标在左（正）时底盘向右避让。
     */
    s_pi_control_latched = true;
    if (target->bearing_deg > 0)
    {
      g_battle_debug.pi_action = BATTLE_PI_ACTION_AVOID_RIGHT;
    }
    else if (target->bearing_deg < 0)
    {
      g_battle_debug.pi_action = BATTLE_PI_ACTION_AVOID_LEFT;
    }
    else
    {
      /* 正前方没有天然左右选择，使用固定配置保证行为可重复。 */
      g_battle_debug.pi_action =
        (PI_TARGET_AVOID_CENTER_TURN_LEFT != 0U) ?
        BATTLE_PI_ACTION_AVOID_LEFT : BATTLE_PI_ACTION_AVOID_RIGHT;
    }
    g_battle_debug.pi_control_latched = true;
    return;
  }

  if (!actionable_type || !target->bearing_valid || !target->distance_valid ||
      (target->confidence < PI_TARGET_MIN_CONFIDENCE))
  {
    /* 有目标但语义/测量/置信度不足时锁存停车，禁止回落到盲目巡逻。 */
    s_pi_control_latched = true;
    g_battle_debug.pi_action = BATTLE_PI_ACTION_HOLD;
    g_battle_debug.pi_control_latched = true;
    return;
  }

  s_pi_control_latched = true;
  g_battle_debug.pi_control_latched = true;
  if (target->bearing_deg > PI_TARGET_ALIGN_MAX_DEG)
  {
    /* 左偏超过 +8°：左转让目标进入画面/雷达正前方。 */
    g_battle_debug.pi_action = BATTLE_PI_ACTION_TURN_LEFT;
  }
  else if (target->bearing_deg < -PI_TARGET_ALIGN_MAX_DEG)
  {
    /* 右偏超过 -8°：右转对准。 */
    g_battle_debug.pi_action = BATTLE_PI_ACTION_TURN_RIGHT;
  }
  else if (target->target_stable)
  {
    /* 仅 Pi 已对准并连续确认“不是禁撞 TAG”时，才允许进入推进行为。 */
    g_battle_debug.pi_action = BATTLE_PI_ACTION_PUSH;
  }
  else
  {
    /* 已进入角度门限但 Pi 尚未连续确认稳定，只停车等待，不提前撞击。 */
    g_battle_debug.pi_action = BATTLE_PI_ACTION_HOLD;
  }
}
