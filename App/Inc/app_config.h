#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#define SYSTEM_CLOCK_HZ              170000000UL

#define MOTOR_TIMER_TICK_HZ            1000000UL
#define MOTOR_PWM_PERIOD_US               20000U
#define MOTOR_PWM_NEUTRAL_US               1500U
#define MOTOR_PWM_MIN_US                   1000U
#define MOTOR_PWM_MAX_US                   2000U
#define MOTOR_SAFE_BOOT_MS                 2000U
#define MOTOR_COMMAND_TIMEOUT_MS            250U
#define DEBUG_FORWARD_SPEED                   15U
#define DEBUG_FORWARD_RUN_MS                2000U
#define DEBUG_FORWARD_RAMP_MS                500U
#define DEBUG_KEY_DEBOUNCE_MS                 20U

/* The legacy forward demo and the battle FSM must never own the motors together. */
#ifndef DEBUG_FORWARD_DEMO_ENABLE
#define DEBUG_FORWARD_DEMO_ENABLE              0U
#endif

#if ((2U * DEBUG_FORWARD_RAMP_MS) > DEBUG_FORWARD_RUN_MS)
#error "DEBUG_FORWARD_RAMP_MS is too long for DEBUG_FORWARD_RUN_MS"
#endif

#define LEGACY_NORMAL_SPEED                  20U
#define LEGACY_IMPACT_SPEED                  30U
#define LEGACY_CLIMB_SPEED                   65U
#define LEGACY_BACK_SPEED                    30U

#define SENSOR_SCAN_PERIOD_MS                 1U
#define SENSOR_DEBOUNCE_MS                    5U

#define VISION_UART_BAUD                 115200U
#define VISION_FRAME_SIZE                      7U
#define VISION_RX_DMA_SIZE                    64U
#define VISION_RX_RING_SIZE                  128U
#define PI_TARGET_TIMEOUT_MS                 200U

#define HWT101_UART_BAUD                  115200U
#define HWT101_RX_DMA_SIZE                    64U
#define HWT101_RX_RING_SIZE                  128U
#define HWT101_FRAME_SIZE                      11U
#define HWT101_DATA_TIMEOUT_MS                500U

/* Battle start selection. Normal competition builds keep KEY1 as the default. */
#define ROBOT_START_MODE_KEY                    0U
#define ROBOT_START_MODE_SENSOR_COVER           1U

#ifndef ROBOT_START_MODE
#define ROBOT_START_MODE ROBOT_START_MODE_KEY
#endif

#define BATTLE_KEY_DEBOUNCE_MS                 20U
#define START_SENSOR_REQUIRED_MASK           0xBEU
#define START_SENSOR_HOLD_MS                  100U

/* 实车车头朝向坡台，登台必须使用 GO；失败后短暂 BACK 退开再重试。 */
#define CLIMB_ACCEL_TARGET_SPEED               56U
#define CLIMB_ACCEL_STEP_SPEED                  4U
#define CLIMB_ACCEL_STEP_MS                    50U
#define CLIMB_ATTEMPT_TIMEOUT_MS             3000U
#define CLIMB_RETRY_BACK_SPEED                 15U
#define CLIMB_RETRY_BACK_MS                  1000U
#define CLIMB_DECEL_END_SPEED                  20U
#define CLIMB_DECEL_STEP_SPEED                  4U
#define CLIMB_DECEL_STEP_MS                    40U
#define CLIMB_SETTLE_MS                       100U

/* 前进登台后车头已经指向台内，默认禁止旧版倒车登台所需的 180° 转身。 */
#define CLIMB_TURN_AROUND_ENABLE                 0U
#define CLIMB_TURN_TARGET_DEG                180.0F
#define CLIMB_TURN_SLOWDOWN_DEG              140.0F
#define CLIMB_TURN_TOLERANCE_DEG              20.0F
#define CLIMB_TURN_FAST_SPEED                  30U
#define CLIMB_TURN_SLOW_SPEED                  15U
#define CLIMB_TURN_FALLBACK_MS                427U
#define CLIMB_TURN_TIMEOUT_MS                 900U

/* Patrol and edge escape. IN4/IN5 are the downward ground-contact sensors. */
#define PATROL_FORWARD_SPEED                   20U
#define ESCAPE_BACK_SPEED                      30U
#define ESCAPE_BACK_MS                        500U
#define ESCAPE_TURN_TARGET_DEG                90.0F
#define ESCAPE_TURN_SLOWDOWN_DEG              65.0F
#define ESCAPE_TURN_TOLERANCE_DEG             15.0F
#define ESCAPE_TURN_FAST_SPEED                 20U
#define ESCAPE_TURN_SLOW_SPEED                 12U
#define ESCAPE_TURN_FALLBACK_MS               365U
#define ESCAPE_TURN_TIMEOUT_MS                700U
#define RECLIMB_APPROACH_SPEED                 10U
#define RECLIMB_APPROACH_MS                   200U
#define BATTLE_TURN_IMU_MAX_STEP_DEG          45.0F

/* Pi 只给出目标语义；STM32 始终保留边缘保护和最终电机控制权。 */
#define PI_TARGET_MIN_CONFIDENCE                50U
#define PI_TARGET_ALIGN_MAX_DEG                   8
#define PI_TARGET_TURN_FAST_THRESHOLD_DEG        30
#define PI_TARGET_TURN_FAST_SPEED                20U
#define PI_TARGET_TURN_SLOW_SPEED                12U
#define PI_TARGET_PUSH_SPEED                     30U
#define PI_TARGET_AVOID_SPEED                    15U
#define PI_TARGET_AVOID_CENTER_TURN_LEFT           1U

/* The separate legacy ADC drop/reclimb sensors have not been mapped on G474. */
#define BATTLE_RECLIMB_ANY_MASK               0x00U
#define BATTLE_RECLIMB_ALL_MASK               0x00U
#define BATTLE_ESCAPE_BOTH_TURN_LEFT             1U

/* Optional short-term straight heading assistance. It is off for first field tests. */
#ifndef HEADING_HOLD_ENABLE
#define HEADING_HOLD_ENABLE                      0U
#endif

#define HEADING_KP                              0.35F
#define HEADING_KD                              0.08F
#define HEADING_CORRECTION_MAX                  8.0F
#define GYRO_YAW_RATE_BIAS_DPS                  0.0F
#define GYRO_LPF_ALPHA                          0.20F
#define HEADING_MAX_DT_MS                        50U
#define STRAIGHT_LEFT_TRIM                        0
#define STRAIGHT_RIGHT_TRIM                       0

#if ((ROBOT_START_MODE != ROBOT_START_MODE_KEY) && \
     (ROBOT_START_MODE != ROBOT_START_MODE_SENSOR_COVER))
#error "ROBOT_START_MODE is invalid"
#endif

#if ((START_SENSOR_REQUIRED_MASK & 0x41U) != 0U)
#error "START_SENSOR_REQUIRED_MASK must ignore IN1 and IN7"
#endif

#if ((CLIMB_ACCEL_TARGET_SPEED > 100U) || \
     (CLIMB_DECEL_END_SPEED > CLIMB_ACCEL_TARGET_SPEED) || \
     (CLIMB_ACCEL_STEP_SPEED == 0U) || (CLIMB_DECEL_STEP_SPEED == 0U))
#error "Invalid climb speed configuration"
#endif

#if ((HEADING_HOLD_ENABLE != 0U) && (HEADING_HOLD_ENABLE != 1U))
#error "HEADING_HOLD_ENABLE must be 0 or 1"
#endif

#if ((CLIMB_TURN_AROUND_ENABLE != 0U) && \
     (CLIMB_TURN_AROUND_ENABLE != 1U))
#error "CLIMB_TURN_AROUND_ENABLE must be 0 or 1"
#endif

#if ((PI_TARGET_ALIGN_MAX_DEG <= 0) || \
     (PI_TARGET_TURN_FAST_THRESHOLD_DEG <= PI_TARGET_ALIGN_MAX_DEG) || \
     (PI_TARGET_MIN_CONFIDENCE > 100U))
#error "Invalid Pi target control configuration"
#endif

#endif /* APP_CONFIG_H */
