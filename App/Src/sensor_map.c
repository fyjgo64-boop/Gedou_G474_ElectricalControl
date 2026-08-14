#include "sensor_map.h"

#include "main.h"

/*
 * 逻辑 IN1..IN8 到 CubeMX 引脚宏的唯一映射表。
 * 表下标同时等于传感器掩码位序，修改硬件接线时只允许在此处同步调整。
 */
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
  /* 返回只读表项；越界时返回 NULL，由扫描层跳过。 */
  if ((uint32_t)channel >= SENSOR_CHANNEL_COUNT)
  {
    return NULL;
  }
  return &s_sensor_map[channel];
}
