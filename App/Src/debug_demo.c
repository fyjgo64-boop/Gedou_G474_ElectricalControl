#include "debug_demo.h"

#include <string.h>
#include "app_config.h"
#include "motor_driver.h"
#include "sensor_driver.h"

volatile uint8_t g_forward_demo_request;
DebugDemoState_t g_debug_demo_state;

static void DebugDemo_UpdateInputs(void)
{
  const SensorSnapshot_t sensors = Sensor_GetSnapshot();
  uint32_t index;

  g_debug_demo_state.raw_mask = sensors.raw_detected_mask;
  g_debug_demo_state.stable_mask = sensors.stable_detected_mask;
  for (index = 0U; index < 8U; ++index)
  {
    g_debug_demo_state.detected[index] =
      ((sensors.stable_detected_mask & (uint8_t)(1U << index)) != 0U) ? 1U : 0U;
  }

  g_debug_demo_state.imu = Hwt101_GetState();
  g_debug_demo_state.imu_valid_frame_count = Hwt101_GetValidFrameCount();
  g_debug_demo_state.imu_checksum_error_count = Hwt101_GetChecksumErrorCount();
  g_debug_demo_state.imu_overflow_count = Hwt101_GetOverflowCount();
}

void DebugDemo_Init(void)
{
  g_forward_demo_request = 0U;
  memset(&g_debug_demo_state, 0, sizeof(g_debug_demo_state));
  DebugDemo_UpdateInputs();
}

void DebugDemo_Process(uint32_t now_ms)
{
  DebugDemo_UpdateInputs();

  if (g_debug_demo_state.forward_active)
  {
    if ((uint32_t)(now_ms - g_debug_demo_state.forward_start_tick_ms) >=
        DEBUG_FORWARD_RUN_MS)
    {
      Chassis_Stop();
      g_debug_demo_state.forward_active = false;
      return;
    }

    if (!Chassis_CommandLegacy(MOTION_GO, DEBUG_FORWARD_SPEED, now_ms))
    {
      Chassis_Stop();
      g_debug_demo_state.forward_active = false;
      ++g_debug_demo_state.forward_rejected_count;
    }
    return;
  }

  if (g_forward_demo_request == 0U)
  {
    return;
  }
  g_forward_demo_request = 0U;

  if (!Motor_IsReady())
  {
    Chassis_Stop();
    ++g_debug_demo_state.forward_rejected_count;
    return;
  }

  g_debug_demo_state.forward_start_tick_ms = now_ms;
  g_debug_demo_state.forward_active = true;
  ++g_debug_demo_state.forward_run_count;
  if (!Chassis_CommandLegacy(MOTION_GO, DEBUG_FORWARD_SPEED, now_ms))
  {
    Chassis_Stop();
    g_debug_demo_state.forward_active = false;
    ++g_debug_demo_state.forward_rejected_count;
  }
}
