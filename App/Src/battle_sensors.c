#include "battle_sensors.h"

#include <stdint.h>
#include "app_config.h"
#include "sensor_driver.h"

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
  return Battle_MaskMatches(mask,
                            BATTLE_CLIMB_COMPLETE_ANY_MASK,
                            BATTLE_CLIMB_COMPLETE_ALL_MASK);
}

bool Battle_IsLeftDanger(void)
{
  const uint8_t mask = Sensor_GetSnapshot().stable_detected_mask;
  return Battle_MaskMatches(mask,
                            BATTLE_LEFT_DANGER_ANY_MASK,
                            BATTLE_LEFT_DANGER_ALL_MASK);
}

bool Battle_IsRightDanger(void)
{
  const uint8_t mask = Sensor_GetSnapshot().stable_detected_mask;
  return Battle_MaskMatches(mask,
                            BATTLE_RIGHT_DANGER_ANY_MASK,
                            BATTLE_RIGHT_DANGER_ALL_MASK);
}

bool Battle_IsReclimbRequired(void)
{
  const uint8_t mask = Sensor_GetSnapshot().stable_detected_mask;
  return Battle_MaskMatches(mask,
                            BATTLE_RECLIMB_ANY_MASK,
                            BATTLE_RECLIMB_ALL_MASK);
}
