#ifndef HWT101_H
#define HWT101_H

#include <stdbool.h>
#include <stdint.h>

typedef struct
{
  /* HWT101 欧拉角，单位 degree。 */
  float roll_deg;
  float pitch_deg;
  float yaw_deg;
  /* HWT101 三轴角速度，单位 degree/second。 */
  float roll_rate_dps;
  float pitch_rate_dps;
  float yaw_rate_dps;
  /* 0x53 角度帧与 0x52 角速度帧各自最后更新时间。 */
  uint32_t last_angle_update_tick_ms;
  uint32_t last_rate_update_tick_ms;
  bool valid;
} ImuState_t;

/* 全局符号用于 Keil Watch 直接观察 IMU 实时值与合法帧累计数。 */
extern ImuState_t g_hwt101_state;
extern uint32_t g_hwt101_valid_frame_count;

/** @brief 校验 UART4=115200 并启动 PC11 RX 的 DMA+IDLE 接收。 */
bool Hwt101_Init(void);

/** @brief 解析环形缓冲中的 0x55 帧，并处理 500 ms 数据失效。 */
void Hwt101_Process(uint32_t now_ms);

/** @brief HAL UART4 DMA/IDLE 回调入口；将 DMA 数据复制到软件环形缓冲。 */
void Hwt101_OnRxEvent(uint16_t size);

/** @brief UART4 错误恢复入口：中止旧接收并重新启动 DMA。 */
void Hwt101_OnError(void);

/** @brief 返回 IMU 状态快照及各类累计诊断计数。 */
ImuState_t Hwt101_GetState(void);
uint32_t Hwt101_GetOverflowCount(void);
uint32_t Hwt101_GetValidFrameCount(void);
uint32_t Hwt101_GetChecksumErrorCount(void);

#endif /* HWT101_H */
