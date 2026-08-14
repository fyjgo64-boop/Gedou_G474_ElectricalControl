#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* ========================== 时钟与电机 PWM ========================== */
/* HSE+PLL 后的系统/TIM2 时钟；Motor_InitSafe() 会在运行时再次核对。 */
#define SYSTEM_CLOCK_HZ              170000000UL

/* TIM2 计数 1 MHz：1 个计数即 1 us；周期 20000 us 即 50 Hz 舵机式 PWM。 */
#define MOTOR_TIMER_TICK_HZ            1000000UL
#define MOTOR_PWM_PERIOD_US               20000U
#define MOTOR_PWM_NEUTRAL_US               1500U
#define MOTOR_PWM_MIN_US                   1000U
#define MOTOR_PWM_MAX_US                   2000U
#define MOTOR_SAFE_BOOT_MS                 2000U
#define MOTOR_COMMAND_TIMEOUT_MS            250U

/* 旧前进演示仅供架空轮验证，正式比赛必须保持关闭以免争夺电机所有权。 */
#define DEBUG_FORWARD_SPEED                   15U
#define DEBUG_FORWARD_RUN_MS                2000U
#define DEBUG_FORWARD_RAMP_MS                500U
#define DEBUG_KEY_DEBOUNCE_MS                 20U

/* 旧前进演示与比赛 FSM 绝不能同时拥有电机。 */
#ifndef DEBUG_FORWARD_DEMO_ENABLE
#define DEBUG_FORWARD_DEMO_ENABLE              0U
#endif

#if ((2U * DEBUG_FORWARD_RAMP_MS) > DEBUG_FORWARD_RUN_MS)
#error "DEBUG_FORWARD_RAMP_MS is too long for DEBUG_FORWARD_RUN_MS"
#endif

/* 旧 F407 例程的速度名，仅作为兼容/对照参数保留。 */
#define LEGACY_NORMAL_SPEED                  20U
#define LEGACY_IMPACT_SPEED                  30U
#define LEGACY_CLIMB_SPEED                   65U
#define LEGACY_BACK_SPEED                    30U

/* ========================== 低有效光电输入 ========================== */
/* 1 ms 扫描；状态连续 5 次一致后才写入 stable_detected_mask。 */
#define SENSOR_SCAN_PERIOD_MS                 1U
#define SENSOR_DEBOUNCE_MS                    5U

/* ========================== Pi→STM32 USART3 ========================= */
/* DMA 块 64 B、软件环形缓冲 128 B；正式目标帧超过 200 ms 即判陈旧。 */
#define VISION_UART_BAUD                 115200U
#define VISION_FRAME_SIZE                      7U
#define VISION_RX_DMA_SIZE                    64U
#define VISION_RX_RING_SIZE                  128U
#define PI_TARGET_TIMEOUT_MS                 200U

/* ============================ HWT101 UART4 =========================== */
/* HWT101 每帧 11 B；角度 0x53、角速度 0x52，500 ms 未更新即失效。 */
#define HWT101_UART_BAUD                  115200U
#define HWT101_RX_DMA_SIZE                    64U
#define HWT101_RX_RING_SIZE                  128U
#define HWT101_FRAME_SIZE                      11U
#define HWT101_DATA_TIMEOUT_MS                500U

/* ============================== 比赛启动 ============================== */
/* 正式比赛默认 KEY1：必须完成一次有效“按下→稳定松开”才启动。 */
#define ROBOT_START_MODE_KEY                    0U
#define ROBOT_START_MODE_SENSOR_COVER           1U

#ifndef ROBOT_START_MODE
#define ROBOT_START_MODE ROBOT_START_MODE_KEY
#endif

#define BATTLE_KEY_DEBOUNCE_MS                 20U
#define START_SENSOR_REQUIRED_MASK           0xBEU
#define START_SENSOR_HOLD_MS                  100U

/* ============================== 倒车冲上 6 cm 擂台 ============================== */
/*
 * 实车车尾朝向无坡面的垂直台沿。最新整车反馈确认：当前 G474 装配中，朝台沿的实际动作对应
 * MOTION_GO，而不是由 F4 符号名直接推断出的 MOTION_BACK。只在登台业务层反转，避免影响
 * 已有巡台、推目标和边缘退避方向；0 表示使用相反映射。
 */
#define CLIMB_PLATFORM_USE_GO                    1U
#define CLIMB_ACCEL_TARGET_SPEED               56U
#define CLIMB_ACCEL_STEP_SPEED                  4U
#define CLIMB_ACCEL_STEP_MS                    50U
#define CLIMB_ATTEMPT_TIMEOUT_MS             3000U
#define CLIMB_RETRY_AWAY_SPEED                 15U
#define CLIMB_RETRY_AWAY_MS                  1000U
#define CLIMB_DECEL_END_SPEED                  20U
#define CLIMB_DECEL_STEP_SPEED                  4U
#define CLIMB_DECEL_STEP_MS                    40U
#define CLIMB_SETTLE_MS                       100U

/* F4 原工程：倒车冲上台面并稳定后左转约 427 ms 完成 180°；默认按定时方式复现。 */
#define CLIMB_TURN_AROUND_ENABLE                 1U
#define CLIMB_TURN_USE_IMU                       0U
#define CLIMB_TURN_TARGET_DEG                180.0F
#define CLIMB_TURN_SLOWDOWN_DEG              140.0F
#define CLIMB_TURN_TOLERANCE_DEG              20.0F
#define CLIMB_TURN_FAST_SPEED                  30U
#define CLIMB_TURN_SLOW_SPEED                  15U
#define CLIMB_TURN_FALLBACK_MS                427U
#define CLIMB_TURN_TIMEOUT_MS                 900U

/* =========================== 巡台与边缘退避 =========================== */
/* IN4/IN5 为向下看地面的前右/前左管；位 0 表示对应一侧已经腾空。 */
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

/* ============================ Pi 目标控制 ============================= */
/* Pi 只给出目标语义；STM32 始终保留边缘保护和最终电机控制权。 */
#define PI_TARGET_MIN_CONFIDENCE                50U
#define PI_TARGET_ALIGN_MAX_DEG                   8
#define PI_TARGET_TURN_FAST_THRESHOLD_DEG        30
#define PI_TARGET_TURN_FAST_SPEED                20U
#define PI_TARGET_TURN_SLOW_SPEED                12U
#define PI_TARGET_PUSH_SPEED                     30U
#define PI_TARGET_AVOID_SPEED                    15U
#define PI_TARGET_AVOID_CENTER_TURN_LEFT           1U

/* 旧工程独立 ADC 掉台传感器尚未映射到 G474，0 掩码表示禁用自动重登判据。 */
#define BATTLE_RECLIMB_ANY_MASK               0x00U
#define BATTLE_RECLIMB_ALL_MASK               0x00U
#define BATTLE_ESCAPE_BOTH_TURN_LEFT             1U

/* ======================== 可选短时直行航向保持 ======================== */
/* 首次场测默认关闭；关闭时仍可使用左右固定 trim，但不积分陀螺仪。 */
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

#if ((CLIMB_PLATFORM_USE_GO != 0U) && (CLIMB_PLATFORM_USE_GO != 1U))
#error "CLIMB_PLATFORM_USE_GO must be 0 or 1"
#endif

#if ((CLIMB_TURN_USE_IMU != 0U) && (CLIMB_TURN_USE_IMU != 1U))
#error "CLIMB_TURN_USE_IMU must be 0 or 1"
#endif

#if ((PI_TARGET_ALIGN_MAX_DEG <= 0) || \
     (PI_TARGET_TURN_FAST_THRESHOLD_DEG <= PI_TARGET_ALIGN_MAX_DEG) || \
     (PI_TARGET_MIN_CONFIDENCE > 100U))
#error "Invalid Pi target control configuration"
#endif

#endif /* APP_CONFIG_H */
