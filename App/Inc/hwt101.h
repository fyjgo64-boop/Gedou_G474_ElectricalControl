#ifndef HWT101_H
#define HWT101_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct
{
  float yaw_deg;
  float yaw_rate_dps;
  uint32_t last_update_tick_ms;
  bool valid;
} ImuState_t;

bool Hwt101_Init(void);
void Hwt101_OnRxEvent(uint16_t size);
void Hwt101_OnError(void);
size_t Hwt101_ReadRaw(uint8_t *destination, size_t capacity);
ImuState_t Hwt101_GetState(void);
uint32_t Hwt101_GetOverflowCount(void);

#endif /* HWT101_H */
