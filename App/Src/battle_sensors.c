#include "battle_sensors.h"

#include <stdint.h>
#include "app_config.h"
#include "sensor_driver.h"
#include "sensor_layout.h"

/*
 * 比赛场地传感器语义层
 * --------------------------------------------------------------------------
 * 本文件只解释“去抖后”的 stable mask，绝不直接读取 GPIO。IN4/IN5 的位 1 表示贴地，
 * 位 0 表示腾空；这与把传感器当作障碍物检测时的直觉容易相反，故集中封装。
 */
static bool s_climb_ground_armed;

static bool Battle_MaskMatches(uint8_t stable_mask,
                               uint8_t any_mask,
                               uint8_t all_mask)
{
  /* 两个掩码都为 0 明确表示该功能未配置，不能把 0==0 误判为触发。 */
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
    /* 第一阶段只等待“双管贴地”，不允许直接用悬空状态完成登台。 */
    if (both_front_ground)
    {
      s_climb_ground_armed = true;
    }
    return false;
  }
  /* 第二阶段检测双管贴地条件消失，即任意前管发生“1→0”腾空沿。 */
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
  /* IN5 未检测到台面：左前轮方向存在掉出台面的风险。 */
  return (mask & SENSOR_MASK_FRONT_LEFT_45) == 0U;
}

bool Battle_IsRightDanger(void)
{
  const uint8_t mask = Sensor_GetSnapshot().stable_detected_mask;
  /* IN4 未检测到台面：右前轮方向存在掉出台面的风险。 */
  return (mask & SENSOR_MASK_FRONT_RIGHT_45) == 0U;
}

bool Battle_IsReclimbRequired(void)
{
  const uint8_t mask = Sensor_GetSnapshot().stable_detected_mask;
  return Battle_MaskMatches(mask,
                            BATTLE_RECLIMB_ANY_MASK,
                            BATTLE_RECLIMB_ALL_MASK);
}
