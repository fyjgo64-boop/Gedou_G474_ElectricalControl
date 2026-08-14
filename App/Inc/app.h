#ifndef APP_H
#define APP_H

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief 初始化应用层全部模块。
 *
 * 调用顺序固定为传感器、调试视图、电机安全启动、Pi 串口、IMU 和比赛状态机。
 * 任一关键外设初始化失败都会锁存应用故障并让比赛状态机进入 FAULT。
 */
void App_Init(void);

/**
 * @brief 执行一次非阻塞应用循环。
 *
 * 本函数必须由 main() 尽可能高频地反复调用；内部模块通过 HAL_GetTick() 自行限频，
 * 不使用阻塞延时，以免耽误串口 DMA 搬运、电机看门狗和边缘保护。
 */
void App_Process(void);

/** @brief 返回应用初始化故障或电机驱动故障是否已经发生。 */
bool App_HasFault(void);

#endif /* APP_H */
