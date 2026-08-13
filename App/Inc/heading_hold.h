#ifndef HEADING_HOLD_H
#define HEADING_HOLD_H

#include <stdbool.h>
#include <stdint.h>
#include "hwt101.h"

typedef struct
{
  bool enabled;
  float relative_heading_deg;
  float heading_error_deg;
  float yaw_rate_filtered_dps;
  float turn_correction;
} HeadingHoldState_t;

void HeadingHold_Init(uint32_t now_ms);
void HeadingHold_Start(uint32_t now_ms);
void HeadingHold_Stop(void);
bool HeadingHold_CommandForward(uint8_t speed,
                                const ImuState_t *imu,
                                uint32_t now_ms);
HeadingHoldState_t HeadingHold_GetState(void);

#endif /* HEADING_HOLD_H */
