#include "sensor_layout.h"

/* 将去抖后的位掩码转换为可读机械方位，方便状态机与 Keil Watch 使用。 */
SensorLayoutState_t g_sensor_layout_state;

static uint8_t SensorLayout_CountBits(uint8_t mask)
{
  /* Brian Kernighan 位计数：每次清除最低的一个 1。 */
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
  /* x&(x-1) 非 0 表示至少有两个检测位。 */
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

static SensorPattern_t SensorLayout_DecodePattern(uint8_t mask, uint8_t detection_count)
{
  /* 只为业务明确使用的精确组合命名，避免把任意多管组合误赋予特殊含义。 */
  if (mask == 0U)
  {
    return SENSOR_PATTERN_NONE;
  }
  if (detection_count == 1U)
  {
    return SENSOR_PATTERN_SINGLE;
  }
  if (mask == SENSOR_MASK_FRONT_STRAIGHT)
  {
    return SENSOR_PATTERN_FRONT_STRAIGHT_PAIR;
  }
  if (mask == SENSOR_MASK_FRONT_45)
  {
    return SENSOR_PATTERN_FRONT_45_PAIR;
  }
  if (mask == SENSOR_MASK_REAR)
  {
    return SENSOR_PATTERN_REAR_PAIR;
  }
  return SENSOR_PATTERN_MULTIPLE_OTHER;
}

void SensorLayout_Update(uint8_t stable_mask)
{
  /* 所有派生字段均来自同一个 stable_mask，保证单次调试快照内部一致。 */
  g_sensor_layout_state.stable_mask = stable_mask;
  g_sensor_layout_state.front_mask = stable_mask & SENSOR_MASK_FRONT;
  g_sensor_layout_state.front_straight_mask = stable_mask & SENSOR_MASK_FRONT_STRAIGHT;
  g_sensor_layout_state.front_45_mask = stable_mask & SENSOR_MASK_FRONT_45;
  g_sensor_layout_state.rear_mask = stable_mask & SENSOR_MASK_REAR;
  g_sensor_layout_state.left_mask = stable_mask & SENSOR_MASK_LEFT_HEMISPHERE;
  g_sensor_layout_state.right_mask = stable_mask & SENSOR_MASK_RIGHT_HEMISPHERE;
  g_sensor_layout_state.detection_count = SensorLayout_CountBits(stable_mask);
  g_sensor_layout_state.single_position = SensorLayout_DecodeSingle(stable_mask);
  g_sensor_layout_state.exact_pattern =
    SensorLayout_DecodePattern(stable_mask, g_sensor_layout_state.detection_count);
}

SensorLayoutState_t SensorLayout_GetState(void)
{
  return g_sensor_layout_state;
}
