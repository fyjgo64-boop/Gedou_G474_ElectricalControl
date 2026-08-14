#ifndef MOTOR_DRIVER_H
#define MOTOR_DRIVER_H

#include <stdbool.h>
#include <stdint.h>

typedef enum
{
  /* 电机编号必须与 board_config.h 的机械位置保持一致。 */
  MOTOR_1 = 0,
  MOTOR_2,
  MOTOR_3,
  MOTOR_4,
  MOTOR_COUNT
} MotorId_t;

typedef enum
{
  /* 底盘离散动作；实际四轮符号矩阵集中定义在 motor_driver.c。 */
  MOTION_STOP = 0,
  MOTION_GO,
  MOTION_BACK,
  MOTION_RIGHT,
  MOTION_LEFT
} Motion_t;

/**
 * @brief 校验 TIM2 时基、启动四路 PWM，并开始 2 s 中位安全等待。
 * @return 配置正确且四个通道全部启动成功时返回 true。
 */
bool Motor_InitSafe(uint32_t now_ms);

/** @brief 维护上电安全等待和 250 ms 命令超时停车。 */
void Motor_Process(uint32_t now_ms);

/** @brief 给单个电机写入微秒脉宽；仅供左右轮差速等受控功能使用。 */
bool Motor_SetPulseUs(MotorId_t motor, uint16_t pulse_us, uint32_t now_ms);

/** @brief 按动作矩阵输出相对 1500 us 中位的脉宽增量。 */
bool Chassis_CommandDeltaUs(Motion_t motion, uint16_t delta_us, uint32_t now_ms);

/** @brief 兼容旧例程的 0..100 速度接口，1 速度单位等于 5 us。 */
bool Chassis_CommandLegacy(Motion_t motion, uint8_t speed, uint32_t now_ms);

/** @brief 立即把四路 PWM 恢复到 1500 us 中位，并取消活动命令。 */
void Chassis_Stop(void);

/** @brief 只有安全等待结束且没有驱动故障时才返回 true。 */
bool Motor_IsReady(void);

/** @brief 返回电机初始化期间锁存的不可恢复故障。 */
bool Motor_HasFault(void);

#endif /* MOTOR_DRIVER_H */
