#ifndef SENSOR_DRIVER_H
#define SENSOR_DRIVER_H

#include <stdbool.h>
#include <stdint.h>
#include "sensor_map.h"

typedef struct
{
  /* 未去抖的低有效检测位；bit0..bit7 分别对应 IN1..IN8。 */
  uint8_t raw_detected_mask;
  /* 每一路持续稳定 SENSOR_DEBOUNCE_MS 后才更新的业务输入。 */
  uint8_t stable_detected_mask;
  /* 最近一次实际 GPIO 扫描的 HAL 毫秒 tick。 */
  uint32_t sample_tick_ms;
} SensorSnapshot_t;

/** @brief 读取一次 GPIO，并以当前值初始化原始/稳定快照。 */
void Sensor_Init(uint32_t now_ms);

/** @brief 按固定周期扫描 8 路输入并执行逐通道去抖。 */
void Sensor_Process(uint32_t now_ms);

/** @brief 返回传感器快照副本，调用者不能直接修改驱动内部状态。 */
SensorSnapshot_t Sensor_GetSnapshot(void);

/** @brief 查询指定通道的去抖后检测状态；越界通道固定返回 false。 */
bool Sensor_IsDetected(SensorChannel_t channel);

#endif /* SENSOR_DRIVER_H */
