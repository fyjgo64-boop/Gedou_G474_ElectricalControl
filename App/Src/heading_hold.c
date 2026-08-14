#include "heading_hold.h"

#include <string.h>
#include "app_config.h"
#include "motor_driver.h"

/*
 * 短时直行航向保持
 * --------------------------------------------------------------------------
 * 进入 PATROL_FORWARD 时把当前车头定义为相对 0°，对 HWT101 yaw_rate 积分得到短时相对航向。
 * 控制律为 KP*航向误差 - KD*角速度，并以左右轮差速施加修正。该功能默认关闭；IMU 无效、
 * 更新间隔过长或数据超时时自动旁路为开环前进，不把传感器故障升级为整车 FAULT。
 */
static HeadingHoldState_t s_state;
#if (HEADING_HOLD_ENABLE != 0U) || \
    (STRAIGHT_LEFT_TRIM != 0) || (STRAIGHT_RIGHT_TRIM != 0)
static uint32_t s_last_update_tick_ms;
#endif
static bool s_active;

#if (HEADING_HOLD_ENABLE != 0U) || \
    (STRAIGHT_LEFT_TRIM != 0) || (STRAIGHT_RIGHT_TRIM != 0)
static float HeadingHold_ClampFloat(float value, float minimum, float maximum)
{
  /* 限制 PD 修正，防止噪声或积分漂移造成突然大幅差速。 */
  if (value < minimum)
  {
    return minimum;
  }
  if (value > maximum)
  {
    return maximum;
  }
  return value;
}

static int32_t HeadingHold_ClampSpeed(int32_t speed)
{
  /* 左右轮速度统一限制在旧接口的 0..100 范围。 */
  if (speed < 0)
  {
    return 0;
  }
  if (speed > 100)
  {
    return 100;
  }
  return speed;
}

static bool HeadingHold_CommandSplit(int32_t left_speed,
                                     int32_t right_speed,
                                     uint32_t now_ms)
{
  /*
   * 右侧电机前进为中位加，左侧电机前进为中位减；
   * 这里直接写四路脉宽，保持与 motor_driver.c 前进矩阵一致。
   */
  const uint16_t right_pulse = (uint16_t)((int32_t)MOTOR_PWM_NEUTRAL_US +
    (right_speed * 5));
  const uint16_t left_pulse = (uint16_t)((int32_t)MOTOR_PWM_NEUTRAL_US -
    (left_speed * 5));

  if (!Motor_SetPulseUs(MOTOR_1, right_pulse, now_ms) ||
      !Motor_SetPulseUs(MOTOR_2, right_pulse, now_ms) ||
      !Motor_SetPulseUs(MOTOR_3, left_pulse, now_ms) ||
      !Motor_SetPulseUs(MOTOR_4, left_pulse, now_ms))
  {
    /* 任一路被拒绝时立即四路停车，避免只驱动半边底盘。 */
    Chassis_Stop();
    return false;
  }
  return true;
}
#endif

void HeadingHold_Init(uint32_t now_ms)
{
  memset(&s_state, 0, sizeof(s_state));
#if (HEADING_HOLD_ENABLE != 0U) || \
    (STRAIGHT_LEFT_TRIM != 0) || (STRAIGHT_RIGHT_TRIM != 0)
  s_last_update_tick_ms = now_ms;
#else
  (void)now_ms;
#endif
  s_active = false;
}

void HeadingHold_Start(uint32_t now_ms)
{
  /* 每段直行重新清零积分，避免把上一次转弯前后的航向误差带入。 */
  memset(&s_state, 0, sizeof(s_state));
  s_state.enabled = (HEADING_HOLD_ENABLE != 0U);
#if (HEADING_HOLD_ENABLE != 0U) || \
    (STRAIGHT_LEFT_TRIM != 0) || (STRAIGHT_RIGHT_TRIM != 0)
  s_last_update_tick_ms = now_ms;
#else
  (void)now_ms;
#endif
  s_active = true;
}

void HeadingHold_Stop(void)
{
  /* 只重置控制器状态；实际停车由比赛状态机统一发出。 */
  s_active = false;
  s_state.enabled = false;
  s_state.turn_correction = 0.0F;
}

bool HeadingHold_CommandForward(uint8_t speed,
                                const ImuState_t *imu,
                                uint32_t now_ms)
{
#if (HEADING_HOLD_ENABLE == 0U) && \
    (STRAIGHT_LEFT_TRIM == 0) && (STRAIGHT_RIGHT_TRIM == 0)
  (void)imu;
  if (!s_active)
  {
    HeadingHold_Start(now_ms);
  }
  s_state.enabled = false;
  s_state.turn_correction = 0.0F;
  /* 默认比赛构建走此分支：零额外浮点控制开销，直接复用已验证前进矩阵。 */
  return Chassis_CommandLegacy(MOTION_GO, speed, now_ms);
#else
  int32_t left_speed;
  int32_t right_speed;
  float correction = 0.0F;
  const uint32_t dt_ms = (uint32_t)(now_ms - s_last_update_tick_ms);
  const bool imu_rate_valid = (imu != NULL) && imu->valid &&
    (imu->last_rate_update_tick_ms != 0U) &&
    ((uint32_t)(now_ms - imu->last_rate_update_tick_ms) <=
     HWT101_DATA_TIMEOUT_MS);

  if (!s_active)
  {
    HeadingHold_Start(now_ms);
  }

  /* dt 过大时不积分，防止主循环暂停后一次性积入巨大角度。 */
  if ((HEADING_HOLD_ENABLE != 0U) && imu_rate_valid &&
      (dt_ms <= HEADING_MAX_DT_MS))
  {
    const float yaw_rate = imu->yaw_rate_dps - GYRO_YAW_RATE_BIAS_DPS;
    /* 一阶低通抑制陀螺仪噪声，再用矩形积分得到短时相对航向。 */
    s_state.yaw_rate_filtered_dps += GYRO_LPF_ALPHA *
      (yaw_rate - s_state.yaw_rate_filtered_dps);
    s_state.relative_heading_deg += s_state.yaw_rate_filtered_dps *
      ((float)dt_ms / 1000.0F);
    s_state.heading_error_deg = -s_state.relative_heading_deg;
    correction = (HEADING_KP * s_state.heading_error_deg) -
      (HEADING_KD * s_state.yaw_rate_filtered_dps);
    correction = HeadingHold_ClampFloat(correction,
                                        -HEADING_CORRECTION_MAX,
                                        HEADING_CORRECTION_MAX);
    s_state.enabled = true;
  }
  else
  {
    /* 反馈不可用时保留已有相对航向用于观察，但本周期修正固定为 0。 */
    s_state.enabled = false;
    s_state.heading_error_deg = -s_state.relative_heading_deg;
    s_state.yaw_rate_filtered_dps = 0.0F;
  }

  s_state.turn_correction = correction;
  s_last_update_tick_ms = now_ms;
  left_speed = HeadingHold_ClampSpeed((int32_t)speed +
    (int32_t)STRAIGHT_LEFT_TRIM - (int32_t)correction);
  right_speed = HeadingHold_ClampSpeed((int32_t)speed +
    (int32_t)STRAIGHT_RIGHT_TRIM + (int32_t)correction);

  /* 正修正提高右轮、降低左轮，对应底盘向左修正。 */
  return HeadingHold_CommandSplit(left_speed, right_speed, now_ms);
#endif
}

HeadingHoldState_t HeadingHold_GetState(void)
{
  return s_state;
}
