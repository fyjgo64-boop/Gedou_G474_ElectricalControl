#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

#include "main.h"

/* 本工程固定使用 8 路低有效 STAB NPN NO 光电输入。 */
#define BOARD_SENSOR_COUNT 8U

/* TIM2 四路 PWM 与电机编号的唯一映射；实际 GPIO 为 PA0..PA3。 */
#define BOARD_MOTOR1_CHANNEL TIM_CHANNEL_1
#define BOARD_MOTOR2_CHANNEL TIM_CHANNEL_2
#define BOARD_MOTOR3_CHANNEL TIM_CHANNEL_3
#define BOARD_MOTOR4_CHANNEL TIM_CHANNEL_4

/*
 * 台架已确认的机械位置：
 * M1=右前、M2=右后、M3=左前、M4=左后。
 * 左右电机安装方向相反，因此“前进”不能简单地给四路相同 PWM 极性。
 */

#endif /* BOARD_CONFIG_H */
