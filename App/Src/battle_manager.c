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

BattleDebugState_t g_battle_debug;

static uint32_t s_climb_attempt_start_tick_ms;
static bool s_key_candidate_pressed;
static bool s_key_stable_pressed;
static bool s_key_press_seen;
static uint32_t s_key_candidate_since_ms;
static bool s_sensor_hold_active;
static uint32_t s_sensor_condition_since_ms;
static uint8_t s_climb_command_speed;
static uint8_t s_climb_decel_start_speed;
static Motion_t s_escape_turn_motion;
static bool s_turn_use_imu;
static float s_turn_last_yaw_deg;
static float s_turn_accumulated_deg;
static PiTargetState_t s_pi_target;
static bool s_pi_control_latched;

static float Battle_AbsFloat(float value)
{
  return (value < 0.0F) ? -value : value;
}

static float Battle_NormalizeYawStep(float delta_deg)
{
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
  return HAL_GPIO_ReadPin(KEY1_GPIO_Port, KEY1_Pin) == GPIO_PIN_RESET;
}

static void Battle_ResetKey(uint32_t now_ms)
{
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
    s_key_press_seen = true;
    return false;
  }
  if (s_key_press_seen)
  {
    s_key_press_seen = false;
    return true;
  }
  return false;
}

static void Battle_StartTurn(const ImuState_t *imu)
{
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
    s_turn_use_imu = false;
    g_battle_debug.battle_phase = BATTLE_PHASE_TURN_TIMED_FALLBACK;
    return 0.0F;
  }
  step = Battle_NormalizeYawStep(imu->yaw_deg - s_turn_last_yaw_deg);
  s_turn_last_yaw_deg = imu->yaw_deg;
  if (Battle_AbsFloat(step) <= BATTLE_TURN_IMU_MAX_STEP_DEG)
  {
    s_turn_accumulated_deg += step;
  }
  return s_turn_accumulated_deg;
}

static void Battle_EnterState(BattleState_t state, uint32_t now_ms)
{
  const ImuState_t imu = Hwt101_GetState();

  g_battle_debug.battle_state = state;
  g_battle_debug.battle_phase = BATTLE_PHASE_NONE;
  g_battle_debug.state_enter_tick = now_ms;
  g_battle_debug.command_forward = 0;
  g_battle_debug.command_turn = 0;

  if (state != BATTLE_STATE_PATROL_FORWARD)
  {
    HeadingHold_Stop();
  }
  if (state == BATTLE_STATE_WAIT_START)
  {
    Battle_ResetKey(now_ms);
    s_sensor_hold_active = false;
    g_battle_debug.sensor_cover_elapsed_ms = 0U;
  }
  else if (state == BATTLE_STATE_CLIMB_ACCEL)
  {
    ++g_battle_debug.climb_attempt_count;
    s_climb_attempt_start_tick_ms = now_ms;
    s_climb_command_speed = 0U;
    BattleSensors_BeginClimbAttempt();
    g_battle_debug.climb_ground_armed = false;
  }
  else if (state == BATTLE_STATE_CLIMB_DECEL)
  {
    s_climb_decel_start_speed = s_climb_command_speed;
  }
  else if ((state == BATTLE_STATE_CLIMB_TURN_AROUND) ||
           (state == BATTLE_STATE_ESCAPE_TURN))
  {
    Battle_StartTurn(&imu);
  }
  else if (state == BATTLE_STATE_PATROL_FORWARD)
  {
    HeadingHold_Start(now_ms);
  }
  else if (state == BATTLE_STATE_FAULT)
  {
    Chassis_Stop();
  }
}

static bool Battle_Command(Motion_t motion, uint8_t speed, uint32_t now_ms)
{
  bool accepted;

  if ((motion == MOTION_STOP) || (speed == 0U))
  {
    Chassis_Stop();
    g_battle_debug.command_forward = 0;
    g_battle_debug.command_turn = 0;
    return true;
  }
  accepted = Chassis_CommandLegacy(motion, speed, now_ms);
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
  Battle_HandlePiTarget(&pi);
}

static bool Battle_CommandPiTarget(uint32_t now_ms)
{
  switch (g_battle_debug.pi_action)
  {
    case BATTLE_PI_ACTION_TURN_LEFT:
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
      return Battle_Command(MOTION_GO, PI_TARGET_PUSH_SPEED, now_ms);

    case BATTLE_PI_ACTION_AVOID_LEFT:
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
  const float progress = (motion == MOTION_LEFT) ?
    signed_progress : -signed_progress;
  uint8_t speed = fast_speed;

  if (s_turn_use_imu)
  {
    if (progress >= (target_deg - tolerance_deg))
    {
      Battle_Command(MOTION_STOP, 0U, now_ms);
      return true;
    }
    if (progress >= slowdown_deg)
    {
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
    Battle_Command(MOTION_STOP, 0U, now_ms);
    return true;
  }

  if (elapsed_ms >= timeout_ms)
  {
    Battle_Command(MOTION_STOP, 0U, now_ms);
    return true;
  }
  return Battle_Command(motion, speed, now_ms);
}

void BattleManager_Init(uint32_t now_ms)
{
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
      Chassis_Stop();
      if (Motor_IsReady())
      {
        Battle_EnterState(BATTLE_STATE_WAIT_START, now_ms);
      }
      break;

    case BATTLE_STATE_WAIT_START:
    {
      const bool sensor_start = Battle_CheckSensorCoverStart(now_ms);
      Chassis_Stop();
      if (((ROBOT_START_MODE == ROBOT_START_MODE_KEY) &&
           Battle_KeyReleasedAfterPress(now_ms)) ||
          ((ROBOT_START_MODE == ROBOT_START_MODE_SENSOR_COVER) &&
           sensor_start))
      {
        g_battle_debug.start_triggered = true;
        Battle_EnterState(BATTLE_STATE_CLIMB_ACCEL, now_ms);
      }
      break;
    }

    case BATTLE_STATE_CLIMB_ACCEL:
    {
      uint32_t speed = (elapsed_ms / CLIMB_ACCEL_STEP_MS) *
        CLIMB_ACCEL_STEP_SPEED;
      if (Battle_IsClimbComplete())
      {
        Battle_EnterState(BATTLE_STATE_CLIMB_DECEL, now_ms);
        break;
      }
      if (speed >= CLIMB_ACCEL_TARGET_SPEED)
      {
        speed = CLIMB_ACCEL_TARGET_SPEED;
        /* 当前机械安装为车头朝坡台，登台方向必须是 GO。 */
        if (!Battle_Command(MOTION_GO, (uint8_t)speed, now_ms))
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
      if (!Battle_Command(MOTION_GO, (uint8_t)speed, now_ms))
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
      if (Battle_IsClimbComplete())
      {
        Battle_EnterState(BATTLE_STATE_CLIMB_DECEL, now_ms);
      }
      else if ((uint32_t)(now_ms - s_climb_attempt_start_tick_ms) >=
               CLIMB_ATTEMPT_TIMEOUT_MS)
      {
        Battle_EnterState(BATTLE_STATE_CLIMB_RETRY_BACK, now_ms);
      }
      else if (!Battle_Command(MOTION_GO, CLIMB_ACCEL_TARGET_SPEED, now_ms))
      {
        Battle_EnterState(BATTLE_STATE_FAULT, now_ms);
      }
      else
      {
        s_climb_command_speed = CLIMB_ACCEL_TARGET_SPEED;
      }
      break;

    case BATTLE_STATE_CLIMB_RETRY_BACK:
      if (elapsed_ms >= CLIMB_RETRY_BACK_MS)
      {
        Battle_EnterState(BATTLE_STATE_CLIMB_ACCEL, now_ms);
      }
      else if (!Battle_Command(MOTION_BACK, CLIMB_RETRY_BACK_SPEED, now_ms))
      {
        Battle_EnterState(BATTLE_STATE_FAULT, now_ms);
      }
      break;

    case BATTLE_STATE_CLIMB_DECEL:
    {
      const uint32_t reduction = (elapsed_ms / CLIMB_DECEL_STEP_MS) *
        CLIMB_DECEL_STEP_SPEED;
      uint32_t speed;

      if (s_climb_decel_start_speed <= CLIMB_DECEL_END_SPEED)
      {
        Battle_Command(MOTION_STOP, 0U, now_ms);
        Battle_EnterState(BATTLE_STATE_CLIMB_SETTLE, now_ms);
        break;
      }
      speed = (reduction >= (uint32_t)(s_climb_decel_start_speed -
        CLIMB_DECEL_END_SPEED)) ? CLIMB_DECEL_END_SPEED :
        ((uint32_t)s_climb_decel_start_speed - reduction);
      if (!Battle_Command(MOTION_GO, (uint8_t)speed, now_ms))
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
      Chassis_Stop();
      if (elapsed_ms >= CLIMB_SETTLE_MS)
      {
#if (CLIMB_TURN_AROUND_ENABLE != 0U)
        Battle_EnterState(BATTLE_STATE_CLIMB_TURN_AROUND, now_ms);
#else
        /* 前进登台后车头朝台内，直接巡台；禁止旧倒车方案的 180° 转身。 */
        Battle_EnterState(BATTLE_STATE_PATROL_FORWARD, now_ms);
#endif
      }
      break;

    case BATTLE_STATE_CLIMB_TURN_AROUND:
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
      if (Battle_IsReclimbRequired())
      {
        Battle_EnterState(BATTLE_STATE_RECLIMB, now_ms);
      }
      else if (left_danger || right_danger)
      {
        if (left_danger && !right_danger)
        {
          s_escape_turn_motion = MOTION_RIGHT;
        }
        else if (right_danger && !left_danger)
        {
          s_escape_turn_motion = MOTION_LEFT;
        }
        else
        {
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
      Chassis_Stop();
      break;
  }
}

void BattleManager_ForceFault(uint32_t now_ms)
{
  if (g_battle_debug.battle_state != BATTLE_STATE_FAULT)
  {
    Battle_EnterState(BATTLE_STATE_FAULT, now_ms);
  }
  Chassis_Stop();
}

void Battle_HandlePiTarget(const PiTargetState_t *target)
{
  const bool actionable_type = (target != NULL) &&
    ((target->target == PI_TARGET_OPPONENT) ||
     (target->target == PI_TARGET_SCORE));
  const bool avoid_type = (target != NULL) &&
    ((target->target == PI_TARGET_AVOID) ||
     (target->target == PI_TARGET_OBSTACLE));

  if (target == NULL)
  {
    memset(&s_pi_target, 0, sizeof(s_pi_target));
    s_pi_control_latched = false;
    g_battle_debug.pi_action = BATTLE_PI_ACTION_NONE;
    g_battle_debug.pi_control_latched = false;
    return;
  }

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
    s_pi_control_latched = false;
    g_battle_debug.pi_action = BATTLE_PI_ACTION_NONE;
    g_battle_debug.pi_control_latched = false;
    return;
  }

  if (avoid_type && target->bearing_valid)
  {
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
    s_pi_control_latched = true;
    g_battle_debug.pi_action = BATTLE_PI_ACTION_HOLD;
    g_battle_debug.pi_control_latched = true;
    return;
  }

  s_pi_control_latched = true;
  g_battle_debug.pi_control_latched = true;
  if (target->bearing_deg > PI_TARGET_ALIGN_MAX_DEG)
  {
    g_battle_debug.pi_action = BATTLE_PI_ACTION_TURN_LEFT;
  }
  else if (target->bearing_deg < -PI_TARGET_ALIGN_MAX_DEG)
  {
    g_battle_debug.pi_action = BATTLE_PI_ACTION_TURN_RIGHT;
  }
  else if (target->target_stable)
  {
    /* 仅 Pi 已对准并连续确认“不是禁撞 TAG”时，才允许进入推进行为。 */
    g_battle_debug.pi_action = BATTLE_PI_ACTION_PUSH;
  }
  else
  {
    g_battle_debug.pi_action = BATTLE_PI_ACTION_HOLD;
  }
}
