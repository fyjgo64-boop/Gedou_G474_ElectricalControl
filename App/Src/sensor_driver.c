#include "sensor_driver.h"

#include "app_config.h"

/* External linkage makes the snapshot visible from any Keil debug context. */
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
    /* STAB NPN NO is represented as detected=true when the GPIO is low. */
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
      s_candidate_mask ^= bit;
      s_debounce_count[index] = 1U;
    }
    else if (s_debounce_count[index] < SENSOR_DEBOUNCE_MS)
    {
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
  if ((uint32_t)channel >= SENSOR_CHANNEL_COUNT)
  {
    return false;
  }
  return (g_sensor_snapshot.stable_detected_mask & (uint8_t)(1U << (uint32_t)channel)) != 0U;
}
