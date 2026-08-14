#include "sensor_driver.h"

#include "app_config.h"

/*
 * 八路低有效光电输入驱动
 * --------------------------------------------------------------------------
 * 每一路独立去抖，原始电平和稳定业务状态同时保留。位 1 统一表示“检测到物体/台面”，
 * 从而把 NPN 常开传感器的低电平有效细节隔离在本文件内。
 */
/* 外部链接使 Keil Watch 能从任意源码上下文直接观察快照。 */
SensorSnapshot_t g_sensor_snapshot;
static uint8_t s_candidate_mask;
static uint8_t s_debounce_count[SENSOR_CHANNEL_COUNT];

static uint8_t Sensor_ReadRawMask(void)
{
  uint8_t mask = 0U;
  uint32_t index;

  for (index = 0U; index < SENSOR_CHANNEL_COUNT; ++index)
  {
    const SensorHardware_t *hardware = SensorMap_Get((SensorChannel_t)index);
    /* STAB NPN NO：GPIO 被拉低表示传感器导通，因此转换为业务位 1。 */
    if ((hardware != NULL) && (HAL_GPIO_ReadPin(hardware->port, hardware->pin) == GPIO_PIN_RESET))
    {
      mask |= (uint8_t)(1U << index);
    }
  }
  return mask;
}

void Sensor_Init(uint32_t now_ms)
{
  uint32_t index;
  /* 初始化时稳定值直接采用当前值，避免等待 5 ms 前出现虚假的全 0 状态。 */
  g_sensor_snapshot.raw_detected_mask = Sensor_ReadRawMask();
  g_sensor_snapshot.stable_detected_mask = g_sensor_snapshot.raw_detected_mask;
  g_sensor_snapshot.sample_tick_ms = now_ms;
  s_candidate_mask = g_sensor_snapshot.raw_detected_mask;
  for (index = 0U; index < SENSOR_CHANNEL_COUNT; ++index)
  {
    s_debounce_count[index] = 0U;
  }
}

void Sensor_Process(uint32_t now_ms)
{
  uint32_t index;
  uint8_t raw_mask;

  /* 无符号减法天然支持 HAL tick 回绕。 */
  if ((uint32_t)(now_ms - g_sensor_snapshot.sample_tick_ms) < SENSOR_SCAN_PERIOD_MS)
  {
    return;
  }
  g_sensor_snapshot.sample_tick_ms = now_ms;
  raw_mask = Sensor_ReadRawMask();
  g_sensor_snapshot.raw_detected_mask = raw_mask;

  for (index = 0U; index < SENSOR_CHANNEL_COUNT; ++index)
  {
    const uint8_t bit = (uint8_t)(1U << index);
    const bool raw_detected = (raw_mask & bit) != 0U;
    const bool candidate_detected = (s_candidate_mask & bit) != 0U;

    if (raw_detected != candidate_detected)
    {
      /* 原始值发生跳变：替换候选值，并从第 1 个一致样本重新计数。 */
      s_candidate_mask ^= bit;
      s_debounce_count[index] = 1U;
    }
    else if (s_debounce_count[index] < SENSOR_DEBOUNCE_MS)
    {
      /* 候选值连续保持足够次数后，才原子地更新该位稳定状态。 */
      ++s_debounce_count[index];
      if (s_debounce_count[index] >= SENSOR_DEBOUNCE_MS)
      {
        if (raw_detected)
        {
          g_sensor_snapshot.stable_detected_mask |= bit;
        }
        else
        {
          g_sensor_snapshot.stable_detected_mask &= (uint8_t)~bit;
        }
      }
    }
  }
}

SensorSnapshot_t Sensor_GetSnapshot(void)
{
  return g_sensor_snapshot;
}

bool Sensor_IsDetected(SensorChannel_t channel)
{
  /* 枚举越界不执行移位，向调用者返回保守的“未检测”。 */
  if ((uint32_t)channel >= SENSOR_CHANNEL_COUNT)
  {
    return false;
  }
  return (g_sensor_snapshot.stable_detected_mask & (uint8_t)(1U << (uint32_t)channel)) != 0U;
}
