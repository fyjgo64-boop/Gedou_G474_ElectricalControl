#include "motor_driver.h"

#include "app_config.h"
#include "board_config.h"
#include "tim.h"

static const uint32_t s_channels[MOTOR_COUNT] =
{
  BOARD_MOTOR1_CHANNEL,
  BOARD_MOTOR2_CHANNEL,
  BOARD_MOTOR3_CHANNEL,
  BOARD_MOTOR4_CHANNEL
};

static const int8_t s_motion_direction[5][MOTOR_COUNT] =
{
  { 0,  0,  0,  0},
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

  if ((timer_clock_hz != SYSTEM_CLOCK_HZ) ||
      ((timer_clock_hz % MOTOR_TIMER_TICK_HZ) != 0U) ||
      (timer_tick_hz != MOTOR_TIMER_TICK_HZ) ||
      ((htim2.Init.Period + 1U) != MOTOR_PWM_PERIOD_US))
  {
    s_fault = true;
    return false;
  }

  Motor_WriteAllNeutral();
  for (index = 0U; index < MOTOR_COUNT; ++index)
  {
    if (HAL_TIM_PWM_Start(&htim2, s_channels[index]) != HAL_OK)
    {
      s_fault = true;
      Motor_WriteAllNeutral();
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

  if (delta_us > (MOTOR_PWM_MAX_US - MOTOR_PWM_NEUTRAL_US))
  {
    delta_us = MOTOR_PWM_MAX_US - MOTOR_PWM_NEUTRAL_US;
  }

  for (index = 0U; index < MOTOR_COUNT; ++index)
  {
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
  if (speed > 100U)
  {
    speed = 100U;
  }
  return Chassis_CommandDeltaUs(motion, (uint16_t)speed * 5U, now_ms);
}

void Chassis_Stop(void)
{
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
