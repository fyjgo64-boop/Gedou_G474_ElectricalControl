#ifndef HWT101_H
#define HWT101_H

#include <stdbool.h>
#include <stdint.h>

typedef struct
{
  float roll_deg;
  float pitch_deg;
  float yaw_deg;
  float roll_rate_dps;
  float pitch_rate_dps;
  float yaw_rate_dps;
  uint32_t last_angle_update_tick_ms;
  uint32_t last_rate_update_tick_ms;
  bool valid;
} ImuState_t;

/* Global on purpose: Keil Watch can inspect all HWT101 values directly. */
extern ImuState_t g_hwt101_state;
extern uint32_t g_hwt101_valid_frame_count;

bool Hwt101_Init(void);
void Hwt101_Process(uint32_t now_ms);
void Hwt101_OnRxEvent(uint16_t size);
void Hwt101_OnError(void);
ImuState_t Hwt101_GetState(void);
uint32_t Hwt101_GetOverflowCount(void);
uint32_t Hwt101_GetValidFrameCount(void);
uint32_t Hwt101_GetChecksumErrorCount(void);

#endif /* HWT101_H */
