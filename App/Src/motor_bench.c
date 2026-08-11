#include "motor_bench.h"

#include <string.h>
#include "app_config.h"
#include "board_config.h"
#include "motor_driver.h"

volatile uint8_t g_motor_bench_request;
volatile bool g_motor_bench_loop_enabled;
MotorBenchState_t g_motor_bench_state;
static bool s_loop_was_enabled;
static uint32_t s_loop_next_tick_ms;

static const int8_t s_forward_sign[MOTOR_COUNT] =
{
  BOARD_MOTOR1_FORWARD_SIGN,
  BOARD_MOTOR2_FORWARD_SIGN,
  BOARD_MOTOR3_FORWARD_SIGN,
  BOARD_MOTOR4_FORWARD_SIGN
};

static uint16_t MotorBench_GetForwardPulse(MotorId_t motor)
{
  return (uint16_t)((int32_t)MOTOR_PWM_NEUTRAL_US +
                    ((int32_t)s_forward_sign[motor] * (int32_t)MOTOR_BENCH_DELTA_US));
}

static bool MotorBench_ApplyActive(uint32_t now_ms)
{
  uint32_t index;

  if (g_motor_bench_state.active_motor == MOTOR_BENCH_ALL_MOTORS)
  {
    for (index = 0U; index < MOTOR_COUNT; ++index)
    {
      if (!Motor_SetPulseUs((MotorId_t)index,
                            MotorBench_GetForwardPulse((MotorId_t)index),
                            now_ms))
      {
        return false;
      }
    }
    return true;
  }

  return Motor_SetPulseUs((MotorId_t)g_motor_bench_state.active_motor,
                          g_motor_bench_state.pulse_us,
                          now_ms);
}

static void MotorBench_Stop(bool completed)
{
  Chassis_Stop();
  if (completed)
  {
    g_motor_bench_state.last_completed_motor = g_motor_bench_state.active_motor;
  }
  g_motor_bench_state.active = false;
  g_motor_bench_state.active_motor = MOTOR_BENCH_NO_MOTOR;
  g_motor_bench_state.pulse_us = MOTOR_PWM_NEUTRAL_US;
}

void MotorBench_Init(void)
{
  g_motor_bench_request = 0U;
  g_motor_bench_loop_enabled = false;
  memset(&g_motor_bench_state, 0, sizeof(g_motor_bench_state));
  g_motor_bench_state.active_motor = MOTOR_BENCH_NO_MOTOR;
  g_motor_bench_state.last_completed_motor = MOTOR_BENCH_NO_MOTOR;
  g_motor_bench_state.pulse_us = MOTOR_PWM_NEUTRAL_US;
  s_loop_was_enabled = false;
  s_loop_next_tick_ms = 0U;
}

void MotorBench_Process(uint32_t now_ms)
{
  uint8_t request;

  if (g_motor_bench_state.active)
  {
    const uint32_t duration_ms =
      (g_motor_bench_state.active_motor == MOTOR_BENCH_ALL_MOTORS) ?
      MOTOR_BENCH_LOOP_RUN_MS : MOTOR_BENCH_SINGLE_DURATION_MS;

    if ((uint32_t)(now_ms - g_motor_bench_state.start_tick_ms) >= duration_ms)
    {
      MotorBench_Stop(true);
      return;
    }

    if (!MotorBench_ApplyActive(now_ms))
    {
      ++g_motor_bench_state.rejected_count;
      MotorBench_Stop(false);
    }
    return;
  }

  if (!g_motor_bench_loop_enabled)
  {
    s_loop_was_enabled = false;
  }
  else
  {
    if (!s_loop_was_enabled)
    {
      s_loop_was_enabled = true;
      s_loop_next_tick_ms = now_ms;
    }

    if ((int32_t)(now_ms - s_loop_next_tick_ms) >= 0)
    {
      g_motor_bench_request = MOTOR_BENCH_ALL_FORWARD_REQUEST;
      s_loop_next_tick_ms = now_ms + MOTOR_BENCH_LOOP_INTERVAL_MS;
    }
  }

  request = g_motor_bench_request;
  if (request == 0U)
  {
    return;
  }
  g_motor_bench_request = 0U;

  if ((request > MOTOR_BENCH_ALL_FORWARD_REQUEST) || !Motor_IsReady())
  {
    ++g_motor_bench_state.rejected_count;
    Chassis_Stop();
    return;
  }

  Chassis_Stop();
  if (request == MOTOR_BENCH_ALL_FORWARD_REQUEST)
  {
    g_motor_bench_state.active_motor = MOTOR_BENCH_ALL_MOTORS;
    g_motor_bench_state.pulse_us = MOTOR_PWM_NEUTRAL_US;
  }
  else
  {
    g_motor_bench_state.active_motor = (uint8_t)(request - 1U);
    g_motor_bench_state.pulse_us =
      MotorBench_GetForwardPulse((MotorId_t)g_motor_bench_state.active_motor);
  }
  g_motor_bench_state.start_tick_ms = now_ms;
  g_motor_bench_state.active = true;
  ++g_motor_bench_state.run_count;

  if (!MotorBench_ApplyActive(now_ms))
  {
    ++g_motor_bench_state.rejected_count;
    MotorBench_Stop(false);
  }
}
