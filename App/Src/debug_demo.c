#include "debug_demo.h"

#include <string.h>
#include "app_config.h"
#include "main.h"
#include "motor_driver.h"
#include "sensor_driver.h"

DebugDemoState_t g_debug_demo_state;
static bool s_key_candidate_pressed;
static bool s_key_press_seen;
static uint32_t s_key_candidate_since_ms;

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

static bool DebugDemo_ReadKeyPressed(void)
{
  return HAL_GPIO_ReadPin(KEY1_GPIO_Port, KEY1_Pin) == GPIO_PIN_RESET;
}

static void DebugDemo_UpdateKey(uint32_t now_ms)
{
  const bool raw_pressed = DebugDemo_ReadKeyPressed();

  g_debug_demo_state.key_raw_pressed = raw_pressed;
  if (raw_pressed != s_key_candidate_pressed)
  {
    s_key_candidate_pressed = raw_pressed;
    s_key_candidate_since_ms = now_ms;
    return;
  }

  if ((g_debug_demo_state.key_stable_pressed == s_key_candidate_pressed) ||
      ((uint32_t)(now_ms - s_key_candidate_since_ms) < DEBUG_KEY_DEBOUNCE_MS))
  {
    return;
  }

  g_debug_demo_state.key_stable_pressed = s_key_candidate_pressed;
  if (s_key_candidate_pressed)
  {
    s_key_press_seen = true;
    ++g_debug_demo_state.key_press_count;
  }
  else if (s_key_press_seen)
  {
    s_key_press_seen = false;
    g_debug_demo_state.key_start_pending = true;
    ++g_debug_demo_state.key_start_count;
  }
}

void DebugDemo_Init(uint32_t now_ms)
{
  const bool initial_pressed = DebugDemo_ReadKeyPressed();

  memset(&g_debug_demo_state, 0, sizeof(g_debug_demo_state));
  g_debug_demo_state.key_raw_pressed = initial_pressed;
  g_debug_demo_state.key_stable_pressed = initial_pressed;
  s_key_candidate_pressed = initial_pressed;
  s_key_press_seen = initial_pressed;
  s_key_candidate_since_ms = now_ms;
  DebugDemo_UpdateInputs();
}

void DebugDemo_Process(uint32_t now_ms)
{
  DebugDemo_UpdateInputs();
  DebugDemo_UpdateKey(now_ms);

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

  if (!g_debug_demo_state.key_start_pending)
  {
    return;
  }

  if (!Motor_IsReady())
  {
    return;
  }

  g_debug_demo_state.key_start_pending = false;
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
