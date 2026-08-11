#ifndef SENSOR_DRIVER_H
#define SENSOR_DRIVER_H

#include <stdbool.h>
#include <stdint.h>
#include "sensor_map.h"

typedef struct
{
  uint8_t raw_detected_mask;
  uint8_t stable_detected_mask;
  uint32_t sample_tick_ms;
} SensorSnapshot_t;

void Sensor_Init(uint32_t now_ms);
void Sensor_Process(uint32_t now_ms);
SensorSnapshot_t Sensor_GetSnapshot(void);
bool Sensor_IsDetected(SensorChannel_t channel);

#endif /* SENSOR_DRIVER_H */
