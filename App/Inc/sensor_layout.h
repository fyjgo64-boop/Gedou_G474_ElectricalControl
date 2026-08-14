#ifndef SENSOR_LAYOUT_H
#define SENSOR_LAYOUT_H

#include <stdint.h>
#include "sensor_map.h"

/* 以下组合掩码只描述机械方位，不改变底层 IN1..IN8 位序。 */
#define SENSOR_MASK_FRONT_STRAIGHT \
  ((uint8_t)(SENSOR_MASK_FRONT_LEFT_STRAIGHT | SENSOR_MASK_FRONT_RIGHT_STRAIGHT))
#define SENSOR_MASK_FRONT_45 \
  ((uint8_t)(SENSOR_MASK_FRONT_LEFT_45 | SENSOR_MASK_FRONT_RIGHT_45))
#define SENSOR_MASK_FRONT \
  ((uint8_t)(SENSOR_MASK_FRONT_STRAIGHT | SENSOR_MASK_FRONT_45))
#define SENSOR_MASK_REAR \
  ((uint8_t)(SENSOR_MASK_REAR_LEFT | SENSOR_MASK_REAR_RIGHT))
#define SENSOR_MASK_LEFT_HEMISPHERE \
  ((uint8_t)(SENSOR_MASK_LEFT_SIDE | SENSOR_MASK_REAR_LEFT | \
             SENSOR_MASK_FRONT_LEFT_45 | SENSOR_MASK_FRONT_LEFT_STRAIGHT))
#define SENSOR_MASK_RIGHT_HEMISPHERE \
  ((uint8_t)(SENSOR_MASK_RIGHT_SIDE | SENSOR_MASK_REAR_RIGHT | \
             SENSOR_MASK_FRONT_RIGHT_45 | SENSOR_MASK_FRONT_RIGHT_STRAIGHT))

typedef enum
{
  /* 对常见精确组合做枚举，其他多管组合统一归入 MULTIPLE_OTHER。 */
  SENSOR_PATTERN_NONE = 0,
  SENSOR_PATTERN_SINGLE,
  SENSOR_PATTERN_FRONT_STRAIGHT_PAIR,
  SENSOR_PATTERN_FRONT_45_PAIR,
  SENSOR_PATTERN_REAR_PAIR,
  SENSOR_PATTERN_MULTIPLE_OTHER
} SensorPattern_t;

typedef struct
{
  /* 原始稳定掩码及按前/后/左/右区域分解后的子掩码。 */
  uint8_t stable_mask;
  uint8_t front_mask;
  uint8_t front_straight_mask;
  uint8_t front_45_mask;
  uint8_t rear_mask;
  uint8_t left_mask;
  uint8_t right_mask;
  uint8_t detection_count;
  SensorPosition_t single_position;
  SensorPattern_t exact_pattern;
} SensorLayoutState_t;

/* 全局符号专供 Keil Watch 从任意源码上下文直接观察。 */
extern SensorLayoutState_t g_sensor_layout_state;

/** @brief 根据去抖掩码更新方位、数量、单点位置和精确模式。 */
void SensorLayout_Update(uint8_t stable_mask);

/** @brief 返回最近一次布局解析结果的副本。 */
SensorLayoutState_t SensorLayout_GetState(void);

#endif /* SENSOR_LAYOUT_H */
