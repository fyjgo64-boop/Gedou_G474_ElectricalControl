#include "battle_sensors.h"

#include <stdint.h>
#include "app_config.h"
#include "sensor_driver.h"
#include "sensor_layout.h"

static bool s_climb_ground_armed;

static bool Battle_MaskMatches(uint8_t stable_mask,
                               uint8_t any_mask,
                               uint8_t all_mask)
{
  if ((any_mask == 0U) && (all_mask == 0U))
  {
    return false;
  }
  if ((all_mask != 0U) && ((stable_mask & all_mask) != all_mask))
  {
    return false;
  }
  return (any_mask == 0U) || ((stable_mask & any_mask) != 0U);
}

bool Battle_IsClimbComplete(void)
{
  const uint8_t mask = Sensor_GetSnapshot().stable_detected_mask;
  const bool both_front_ground =
    (mask & SENSOR_MASK_FRONT_45) == SENSOR_MASK_FRONT_45;

  if (!s_climb_ground_armed)
  {
    if (both_front_ground)
    {
      s_climb_ground_armed = true;
    }
    return false;
  }
  return !both_front_ground;
}

void BattleSensors_BeginClimbAttempt(void)
{
  s_climb_ground_armed = false;
}

bool Battle_IsClimbGroundArmed(void)
{
  return s_climb_ground_armed;
}

bool Battle_IsLeftDanger(void)
{
  const uint8_t mask = Sensor_GetSnapshot().stable_detected_mask;
  return (mask & SENSOR_MASK_FRONT_LEFT_45) == 0U;
}

bool Battle_IsRightDanger(void)
{
  const uint8_t mask = Sensor_GetSnapshot().stable_detected_mask;
  return (mask & SENSOR_MASK_FRONT_RIGHT_45) == 0U;
}

bool Battle_IsReclimbRequired(void)
{
  const uint8_t mask = Sensor_GetSnapshot().stable_detected_mask;
  return Battle_MaskMatches(mask,
                            BATTLE_RECLIMB_ANY_MASK,
                            BATTLE_RECLIMB_ALL_MASK);
}
