#include "debug_demo.h"

#include <string.h>
#include "app_config.h"
#include "main.h"
#include "motor_driver.h"
#include "pi_link_protocol.h"
#include "sensor_driver.h"
#include "vision_uart.h"

volatile uint8_t g_forward_demo_request;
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
  g_debug_demo_state.pi_target = PiTargetProtocol_GetState();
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

#if (DEBUG_FORWARD_DEMO_ENABLE != 0U)
#define DEBUG_SCURVE_Q16_ONE 65536UL

static uint32_t DebugDemo_GetSCurveQ16(uint32_t ramp_elapsed_ms)
{
  uint64_t x;
  uint64_t x2;
  uint64_t x3;
  uint64_t x4;
  uint64_t x5;
  int64_t curve;

  if (ramp_elapsed_ms >= DEBUG_FORWARD_RAMP_MS)
  {
    return DEBUG_SCURVE_Q16_ONE;
  }

  x = ((uint64_t)ramp_elapsed_ms * DEBUG_SCURVE_Q16_ONE) /
      DEBUG_FORWARD_RAMP_MS;
  x2 = (x * x) >> 16U;
  x3 = (x2 * x) >> 16U;
  x4 = (x3 * x) >> 16U;
  x5 = (x4 * x) >> 16U;
  /* Quintic smoothstep: 6x^5 - 15x^4 + 10x^3. */
  curve = (6LL * (int64_t)x5) - (15LL * (int64_t)x4) +
          (10LL * (int64_t)x3);

  if (curve < 0LL)
  {
    return 0U;
  }
  if (curve > (int64_t)DEBUG_SCURVE_Q16_ONE)
  {
    return DEBUG_SCURVE_Q16_ONE;
  }
  return (uint32_t)curve;
}

static uint16_t DebugDemo_GetForwardDeltaUs(uint32_t elapsed_ms)
{
  const uint16_t target_delta_us = (uint16_t)DEBUG_FORWARD_SPEED * 5U;
  uint32_t curve_q16;

  if (elapsed_ms < DEBUG_FORWARD_RAMP_MS)
  {
    g_debug_demo_state.forward_phase = DEBUG_FORWARD_RAMP_UP;
    curve_q16 = DebugDemo_GetSCurveQ16(elapsed_ms);
    return (uint16_t)(((uint32_t)target_delta_us * curve_q16 + 32768U) >> 16U);
  }

  if (elapsed_ms < (DEBUG_FORWARD_RUN_MS - DEBUG_FORWARD_RAMP_MS))
  {
    g_debug_demo_state.forward_phase = DEBUG_FORWARD_CRUISE;
    return target_delta_us;
  }

  g_debug_demo_state.forward_phase = DEBUG_FORWARD_RAMP_DOWN;
  curve_q16 = DebugDemo_GetSCurveQ16(
    elapsed_ms - (DEBUG_FORWARD_RUN_MS - DEBUG_FORWARD_RAMP_MS));
  return (uint16_t)(target_delta_us -
                    (((uint32_t)target_delta_us * curve_q16 + 32768U) >> 16U));
}

static bool DebugDemo_ApplyForward(uint32_t now_ms)
{
  const uint32_t elapsed_ms =
    (uint32_t)(now_ms - g_debug_demo_state.forward_start_tick_ms);

  g_debug_demo_state.forward_delta_us =
    DebugDemo_GetForwardDeltaUs(elapsed_ms);
  return Chassis_CommandDeltaUs(MOTION_GO,
                                g_debug_demo_state.forward_delta_us,
                                now_ms);
}

static void DebugDemo_StopForward(void)
{
  Chassis_Stop();
  g_debug_demo_state.forward_active = false;
  g_debug_demo_state.forward_phase = DEBUG_FORWARD_IDLE;
  g_debug_demo_state.forward_delta_us = 0U;
}
#endif

void DebugDemo_Init(uint32_t now_ms)
{
  const bool initial_pressed = DebugDemo_ReadKeyPressed();

  memset(&g_debug_demo_state, 0, sizeof(g_debug_demo_state));
  g_forward_demo_request = 0U;
  g_debug_demo_state.key_raw_pressed = initial_pressed;
  g_debug_demo_state.key_stable_pressed = initial_pressed;
  s_key_candidate_pressed = initial_pressed;
  s_key_press_seen = initial_pressed;
  s_key_candidate_since_ms = now_ms;
  DebugDemo_UpdateInputs();
}

void DebugDemo_Process(uint32_t now_ms)
{
#if (DEBUG_FORWARD_DEMO_ENABLE == 0U)
  DebugDemo_UpdateInputs();
  DebugDemo_UpdateKey(now_ms);
  g_forward_demo_request = 0U;
  g_debug_demo_state.key_start_pending = false;
  return;
#else
  bool watch_request;

  DebugDemo_UpdateInputs();
  DebugDemo_UpdateKey(now_ms);

  if (g_debug_demo_state.forward_active)
  {
    if ((uint32_t)(now_ms - g_debug_demo_state.forward_start_tick_ms) >=
        DEBUG_FORWARD_RUN_MS)
    {
      DebugDemo_StopForward();
      return;
    }

    if (!DebugDemo_ApplyForward(now_ms))
    {
      DebugDemo_StopForward();
      ++g_debug_demo_state.forward_rejected_count;
    }
    return;
  }

  watch_request = (g_forward_demo_request != 0U);
  if (!g_debug_demo_state.key_start_pending && !watch_request)
  {
    return;
  }

  if (watch_request)
  {
    g_forward_demo_request = 0U;
  }

  if (!Motor_IsReady())
  {
    if (watch_request)
    {
      ++g_debug_demo_state.forward_rejected_count;
    }
    return;
  }

  g_debug_demo_state.key_start_pending = false;
  g_debug_demo_state.forward_start_tick_ms = now_ms;
  g_debug_demo_state.forward_active = true;
  g_debug_demo_state.forward_phase = DEBUG_FORWARD_RAMP_UP;
  g_debug_demo_state.forward_delta_us = 0U;
  ++g_debug_demo_state.forward_run_count;
  if (!DebugDemo_ApplyForward(now_ms))
  {
    DebugDemo_StopForward();
    ++g_debug_demo_state.forward_rejected_count;
  }
#endif
}
