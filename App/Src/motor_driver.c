#include "motor_driver.h"

#include "app_config.h"
#include "board_config.h"
#include "tim.h"

/*
 * 四轮 PWM 电机驱动
 * --------------------------------------------------------------------------
 * TIM2 CH1..CH4 使用 50 Hz、1000..2000 us 脉宽，1500 us 为停止中位。
 * 本层只接受离散底盘动作或明确脉宽，不包含比赛策略；所有运动命令都必须持续刷新看门狗。
 */
static const uint32_t s_channels[MOTOR_COUNT] =
{
  BOARD_MOTOR1_CHANNEL,
  BOARD_MOTOR2_CHANNEL,
  BOARD_MOTOR3_CHANNEL,
  BOARD_MOTOR4_CHANNEL
};

static const int8_t s_motion_direction[5][MOTOR_COUNT] =
{
  /* STOP、GO、BACK、RIGHT、LEFT；列顺序为右前、右后、左前、左后。 */
  { 0,  0,  0,  0},
  /* 左右电机物理安装相反，所以前进矩阵为 +,+,-,-。 */
  { 1,  1, -1, -1},
  {-1, -1,  1,  1},
  {-1, -1, -1, -1},
  { 1,  1,  1,  1}
};

static bool s_ready;
static bool s_fault;
static bool s_command_active;
static uint32_t s_boot_tick_ms;
static uint32_t s_last_command_tick_ms;

static uint32_t Motor_GetTim2ClockHz(void)
{
  RCC_ClkInitTypeDef clock_config = {0};
  uint32_t flash_latency = 0U;
  uint32_t timer_clock_hz;

  /* APB 分频不为 1 时，STM32 定时器时钟会自动乘 2，必须按硬件规则计算。 */
  HAL_RCC_GetClockConfig(&clock_config, &flash_latency);
  timer_clock_hz = HAL_RCC_GetPCLK1Freq();
  if (clock_config.APB1CLKDivider != RCC_HCLK_DIV1)
  {
    timer_clock_hz *= 2U;
  }
  return timer_clock_hz;
}

static uint16_t Motor_ClampPulse(uint16_t pulse_us)
{
  /* 防止错误参数突破电调/连续旋转执行器允许的 1000..2000 us 范围。 */
  if (pulse_us < MOTOR_PWM_MIN_US)
  {
    return MOTOR_PWM_MIN_US;
  }
  if (pulse_us > MOTOR_PWM_MAX_US)
  {
    return MOTOR_PWM_MAX_US;
  }
  return pulse_us;
}

static void Motor_WriteAllNeutral(void)
{
  /* 该函数不依赖 s_ready，可用于初始化失败或 FAULT 时的紧急回中位。 */
  uint32_t index;
  for (index = 0U; index < MOTOR_COUNT; ++index)
  {
    __HAL_TIM_SET_COMPARE(&htim2, s_channels[index], MOTOR_PWM_NEUTRAL_US);
  }
}

bool Motor_InitSafe(uint32_t now_ms)
{
  uint32_t index;
  const uint32_t timer_clock_hz = Motor_GetTim2ClockHz();
  const uint32_t timer_tick_hz = timer_clock_hz / (htim2.Init.Prescaler + 1U);

  s_ready = false;
  s_fault = false;
  s_command_active = false;
  s_boot_tick_ms = now_ms;
  s_last_command_tick_ms = now_ms;

  /*
   * 运行时验证 CubeMX 配置确实产生 1 us 计数和 20 ms 周期。
   * 若工程时钟或 TIM2 参数被误改，禁止用错误脉宽直接驱动四个电机。
   */
  if ((timer_clock_hz != SYSTEM_CLOCK_HZ) ||
      ((timer_clock_hz % MOTOR_TIMER_TICK_HZ) != 0U) ||
      (timer_tick_hz != MOTOR_TIMER_TICK_HZ) ||
      ((htim2.Init.Period + 1U) != MOTOR_PWM_PERIOD_US))
  {
    s_fault = true;
    return false;
  }

  /* 先写中位再逐通道启动 PWM，避免启动瞬间沿用未初始化 CCR。 */
  Motor_WriteAllNeutral();
  for (index = 0U; index < MOTOR_COUNT; ++index)
  {
    if (HAL_TIM_PWM_Start(&htim2, s_channels[index]) != HAL_OK)
    {
      s_fault = true;
      Motor_WriteAllNeutral();
      /* 逆序关闭已经成功启动的通道，使初始化失败保持可预测状态。 */
      while (index > 0U)
      {
        --index;
        (void)HAL_TIM_PWM_Stop(&htim2, s_channels[index]);
      }
      return false;
    }
  }
  return true;
}

void Motor_Process(uint32_t now_ms)
{
  if (s_fault)
  {
    Motor_WriteAllNeutral();
    return;
  }

  if (!s_ready)
  {
    /* 上电后持续 2 s 中位，给电调完成自检/解锁，不接受任何运动命令。 */
    Motor_WriteAllNeutral();
    if ((uint32_t)(now_ms - s_boot_tick_ms) >= MOTOR_SAFE_BOOT_MS)
    {
      s_ready = true;
    }
    return;
  }

  if (s_command_active &&
      ((uint32_t)(now_ms - s_last_command_tick_ms) >= MOTOR_COMMAND_TIMEOUT_MS))
  {
    /* 状态机卡死或主循环停止刷新命令时，硬性回到中位。 */
    Chassis_Stop();
  }
}

bool Motor_SetPulseUs(MotorId_t motor, uint16_t pulse_us, uint32_t now_ms)
{
  if (s_fault || !s_ready || ((uint32_t)motor >= MOTOR_COUNT))
  {
    Motor_WriteAllNeutral();
    return false;
  }

  __HAL_TIM_SET_COMPARE(&htim2, s_channels[motor], Motor_ClampPulse(pulse_us));
  /* 单路差速同样视为活动命令，必须刷新统一看门狗。 */
  s_last_command_tick_ms = now_ms;
  s_command_active = true;
  return true;
}

bool Chassis_CommandDeltaUs(Motion_t motion, uint16_t delta_us, uint32_t now_ms)
{
  uint32_t index;

  if (s_fault || !s_ready || ((uint32_t)motion > (uint32_t)MOTION_LEFT))
  {
    Motor_WriteAllNeutral();
    return false;
  }

  /* 最大增量 500 us，保证中位加减后仍位于 1000..2000 us。 */
  if (delta_us > (MOTOR_PWM_MAX_US - MOTOR_PWM_NEUTRAL_US))
  {
    delta_us = MOTOR_PWM_MAX_US - MOTOR_PWM_NEUTRAL_US;
  }

  for (index = 0U; index < MOTOR_COUNT; ++index)
  {
    /* 使用台架确认的符号矩阵把底盘动作一次性展开到四个 CCR。 */
    const int32_t pulse_us = (int32_t)MOTOR_PWM_NEUTRAL_US +
                             ((int32_t)s_motion_direction[motion][index] *
                              (int32_t)delta_us);
    __HAL_TIM_SET_COMPARE(&htim2, s_channels[index], Motor_ClampPulse((uint16_t)pulse_us));
  }
  s_last_command_tick_ms = now_ms;
  s_command_active = (motion != MOTION_STOP) && (delta_us != 0U);
  return true;
}

bool Chassis_CommandLegacy(Motion_t motion, uint8_t speed, uint32_t now_ms)
{
  /* 旧工程速度范围为 0..100，对应相对中位 0..500 us。 */
  if (speed > 100U)
  {
    speed = 100U;
  }
  return Chassis_CommandDeltaUs(motion, (uint16_t)speed * 5U, now_ms);
}

void Chassis_Stop(void)
{
  /* 停车不锁存 fault，后续合法状态仍可以重新发起运动。 */
  Motor_WriteAllNeutral();
  s_command_active = false;
}

bool Motor_IsReady(void)
{
  return s_ready && !s_fault;
}

bool Motor_HasFault(void)
{
  return s_fault;
}
