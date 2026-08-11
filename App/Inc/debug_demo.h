#ifndef DEBUG_DEMO_H
#define DEBUG_DEMO_H

#include <stdbool.h>
#include <stdint.h>
#include "hwt101.h"

typedef struct
{
  uint8_t raw_mask;
  uint8_t stable_mask;
  uint8_t detected[8];
  ImuState_t imu;
  uint32_t imu_valid_frame_count;
  uint32_t imu_checksum_error_count;
  uint32_t imu_overflow_count;
  bool forward_active;
  uint32_t forward_start_tick_ms;
  uint32_t forward_run_count;
  uint32_t forward_rejected_count;
} DebugDemoState_t;

/* Write 1 in Keil Watch to drive straight forward slowly for 2 s, then stop. */
extern volatile uint8_t g_forward_demo_request;
/* One global view containing all eight sensors, IMU values and forward-test state. */
extern DebugDemoState_t g_debug_demo_state;

void DebugDemo_Init(void);
void DebugDemo_Process(uint32_t now_ms);

#endif /* DEBUG_DEMO_H */
