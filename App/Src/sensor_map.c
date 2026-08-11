#include "sensor_map.h"

#include "main.h"

static const SensorHardware_t s_sensor_map[SENSOR_CHANNEL_COUNT] =
{
  {IN1_GPIO_Port, IN1_Pin},
  {IN2_GPIO_Port, IN2_Pin},
  {IN3_GPIO_Port, IN3_Pin},
  {IN4_GPIO_Port, IN4_Pin},
  {IN5_GPIO_Port, IN5_Pin},
  {IN6_GPIO_Port, IN6_Pin},
  {IN7_GPIO_Port, IN7_Pin},
  {IN8_GPIO_Port, IN8_Pin}
};

const SensorHardware_t *SensorMap_Get(SensorChannel_t channel)
{
  if ((uint32_t)channel >= SENSOR_CHANNEL_COUNT)
  {
    return NULL;
  }
  return &s_sensor_map[channel];
}
