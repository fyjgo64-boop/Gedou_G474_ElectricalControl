#include "motor_bench.h"

#include <string.h>
#include "app_config.h"
#include "motor_driver.h"

volatile uint8_t g_motor_bench_request;
MotorBenchState_t g_motor_bench_state;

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
  memset(&g_motor_bench_state, 0, sizeof(g_motor_bench_state));
  g_motor_bench_state.active_motor = MOTOR_BENCH_NO_MOTOR;
  g_motor_bench_state.last_completed_motor = MOTOR_BENCH_NO_MOTOR;
  g_motor_bench_state.pulse_us = MOTOR_PWM_NEUTRAL_US;
}

void MotorBench_Process(uint32_t now_ms)
{
  uint8_t request;

  if (g_motor_bench_state.active)
  {
    if ((uint32_t)(now_ms - g_motor_bench_state.start_tick_ms) >= MOTOR_BENCH_DURATION_MS)
    {
      MotorBench_Stop(true);
      return;
    }

    if (!Motor_SetPulseUs((MotorId_t)g_motor_bench_state.active_motor,
                          g_motor_bench_state.pulse_us,
                          now_ms))
    {
      ++g_motor_bench_state.rejected_count;
      MotorBench_Stop(false);
    }
    return;
  }

  request = g_motor_bench_request;
  if (request == 0U)
  {
    return;
  }
  g_motor_bench_request = 0U;

  if ((request > MOTOR_COUNT) || !Motor_IsReady())
  {
    ++g_motor_bench_state.rejected_count;
    Chassis_Stop();
    return;
  }

  Chassis_Stop();
  g_motor_bench_state.active_motor = (uint8_t)(request - 1U);
  g_motor_bench_state.pulse_us = (uint16_t)(MOTOR_PWM_NEUTRAL_US + MOTOR_BENCH_DELTA_US);
  g_motor_bench_state.start_tick_ms = now_ms;
  g_motor_bench_state.active = true;
  ++g_motor_bench_state.run_count;

  if (!Motor_SetPulseUs((MotorId_t)g_motor_bench_state.active_motor,
                        g_motor_bench_state.pulse_us,
                        now_ms))
  {
    ++g_motor_bench_state.rejected_count;
    MotorBench_Stop(false);
  }
}
