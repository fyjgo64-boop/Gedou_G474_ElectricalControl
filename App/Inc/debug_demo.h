#ifndef DEBUG_DEMO_H
#define DEBUG_DEMO_H

#include <stdbool.h>
#include <stdint.h>
#include "hwt101.h"
#include "pi_link_protocol.h"

typedef enum
{
  DEBUG_FORWARD_IDLE = 0,
  DEBUG_FORWARD_RAMP_UP,
  DEBUG_FORWARD_CRUISE,
  DEBUG_FORWARD_RAMP_DOWN
} DebugForwardPhase_t;

typedef struct
{
  uint8_t raw_mask;
  uint8_t stable_mask;
  uint8_t detected[8];
  ImuState_t imu;
  uint32_t imu_valid_frame_count;
  uint32_t imu_checksum_error_count;
  uint32_t imu_overflow_count;
  PiTargetState_t pi_target;
  bool key_raw_pressed;
  bool key_stable_pressed;
  bool key_start_pending;
  uint32_t key_press_count;
  uint32_t key_start_count;
  bool forward_active;
  DebugForwardPhase_t forward_phase;
  uint16_t forward_delta_us;
  uint32_t forward_start_tick_ms;
  uint32_t forward_run_count;
  uint32_t forward_rejected_count;
} DebugDemoState_t;

/* Write 1 in Keil Watch to request the original forward demo. */
extern volatile uint8_t g_forward_demo_request;
/* One global view containing all eight sensors, IMU values and forward-test state. */
extern DebugDemoState_t g_debug_demo_state;

void DebugDemo_Init(uint32_t now_ms);
void DebugDemo_Process(uint32_t now_ms);

#endif /* DEBUG_DEMO_H */
