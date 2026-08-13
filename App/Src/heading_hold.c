#include "heading_hold.h"

#include <string.h>
#include "app_config.h"
#include "motor_driver.h"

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
  const uint16_t right_pulse = (uint16_t)((int32_t)MOTOR_PWM_NEUTRAL_US +
    (right_speed * 5));
  const uint16_t left_pulse = (uint16_t)((int32_t)MOTOR_PWM_NEUTRAL_US -
    (left_speed * 5));

  if (!Motor_SetPulseUs(MOTOR_1, right_pulse, now_ms) ||
      !Motor_SetPulseUs(MOTOR_2, right_pulse, now_ms) ||
      !Motor_SetPulseUs(MOTOR_3, left_pulse, now_ms) ||
      !Motor_SetPulseUs(MOTOR_4, left_pulse, now_ms))
  {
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

  if ((HEADING_HOLD_ENABLE != 0U) && imu_rate_valid &&
      (dt_ms <= HEADING_MAX_DT_MS))
  {
    const float yaw_rate = imu->yaw_rate_dps - GYRO_YAW_RATE_BIAS_DPS;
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

  return HeadingHold_CommandSplit(left_speed, right_speed, now_ms);
#endif
}

HeadingHoldState_t HeadingHold_GetState(void)
{
  return s_state;
}
