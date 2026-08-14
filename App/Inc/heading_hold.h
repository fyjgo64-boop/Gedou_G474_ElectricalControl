#ifndef HEADING_HOLD_H
#define HEADING_HOLD_H

#include <stdbool.h>
#include <stdint.h>
#include "hwt101.h"

typedef struct
{
  /* enabled 表示本周期确实使用了有效陀螺仪反馈，而不只是功能宏已打开。 */
  bool enabled;
  /* 从进入直行状态起积分得到的相对航向及其负反馈误差，单位 degree。 */
  float relative_heading_deg;
  float heading_error_deg;
  float yaw_rate_filtered_dps;
  float turn_correction;
} HeadingHoldState_t;

/** @brief 清空航向保持积分器与滤波器。 */
void HeadingHold_Init(uint32_t now_ms);

/** @brief 开始一段新的直行，当前车头方向被定义为相对 0°。 */
void HeadingHold_Start(uint32_t now_ms);

/** @brief 停止积分并清除当前转向修正，但不会主动改写电机。 */
void HeadingHold_Stop(void);

/**
 * @brief 输出前进命令；启用时对左右轮施加 PD 差速修正。
 * @return 四路电机命令全部被接受时返回 true，否则停车并返回 false。
 */
bool HeadingHold_CommandForward(uint8_t speed,
                                const ImuState_t *imu,
                                uint32_t now_ms);
HeadingHoldState_t HeadingHold_GetState(void);

#endif /* HEADING_HOLD_H */
