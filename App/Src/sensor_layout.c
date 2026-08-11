#include "sensor_layout.h"

SensorLayoutState_t g_sensor_layout_state;

static uint8_t SensorLayout_CountBits(uint8_t mask)
{
  uint8_t count = 0U;
  while (mask != 0U)
  {
    mask &= (uint8_t)(mask - 1U);
    ++count;
  }
  return count;
}

static SensorPosition_t SensorLayout_DecodeSingle(uint8_t mask)
{
  uint32_t index;

  if (mask == 0U)
  {
    return SENSOR_POSITION_NONE;
  }
  if ((mask & (uint8_t)(mask - 1U)) != 0U)
  {
    return SENSOR_POSITION_MULTIPLE;
  }

  for (index = 0U; index < SENSOR_CHANNEL_COUNT; ++index)
  {
    if ((mask & (uint8_t)(1U << index)) != 0U)
    {
      return (SensorPosition_t)index;
    }
  }
  return SENSOR_POSITION_NONE;
}

void SensorLayout_Update(uint8_t stable_mask)
{
  g_sensor_layout_state.stable_mask = stable_mask;
  g_sensor_layout_state.front_mask = stable_mask & SENSOR_MASK_FRONT;
  g_sensor_layout_state.front_straight_mask = stable_mask & SENSOR_MASK_FRONT_STRAIGHT;
  g_sensor_layout_state.front_45_mask = stable_mask & SENSOR_MASK_FRONT_45;
  g_sensor_layout_state.rear_mask = stable_mask & SENSOR_MASK_REAR;
  g_sensor_layout_state.left_mask = stable_mask & SENSOR_MASK_LEFT_HEMISPHERE;
  g_sensor_layout_state.right_mask = stable_mask & SENSOR_MASK_RIGHT_HEMISPHERE;
  g_sensor_layout_state.detection_count = SensorLayout_CountBits(stable_mask);
  g_sensor_layout_state.single_position = SensorLayout_DecodeSingle(stable_mask);
}

SensorLayoutState_t SensorLayout_GetState(void)
{
  return g_sensor_layout_state;
}
