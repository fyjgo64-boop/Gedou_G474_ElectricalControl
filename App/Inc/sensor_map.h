#ifndef SENSOR_MAP_H
#define SENSOR_MAP_H

#include <stdint.h>
#include "stm32g4xx_hal.h"

typedef enum
{
  SENSOR_CH_IN1 = 0,
  SENSOR_CH_IN2,
  SENSOR_CH_IN3,
  SENSOR_CH_IN4,
  SENSOR_CH_IN5,
  SENSOR_CH_IN6,
  SENSOR_CH_IN7,
  SENSOR_CH_IN8,
  SENSOR_CHANNEL_COUNT
} SensorChannel_t;

typedef struct
{
  GPIO_TypeDef *port;
  uint16_t pin;
} SensorHardware_t;

const SensorHardware_t *SensorMap_Get(SensorChannel_t channel);

#endif /* SENSOR_MAP_H */
