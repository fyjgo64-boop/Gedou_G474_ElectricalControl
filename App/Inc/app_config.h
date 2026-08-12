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

#endif /* APP_CONFIG_H */
