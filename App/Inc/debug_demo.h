#ifndef DEBUG_DEMO_H
#define DEBUG_DEMO_H

#include <stdbool.h>
#include <stdint.h>
#include "hwt101.h"
#include "pi_link_protocol.h"

typedef enum
{
  /* 仅用于架空轮台架测试的五次曲线阶段。 */
  DEBUG_FORWARD_IDLE = 0,
  DEBUG_FORWARD_RAMP_UP,
  DEBUG_FORWARD_CRUISE,
  DEBUG_FORWARD_RAMP_DOWN
} DebugForwardPhase_t;

typedef struct
{
  /* 传感器、IMU、Pi 串口和按键的集中 Keil Watch 视图。 */
  uint8_t raw_mask;
  uint8_t stable_mask;
  uint8_t detected[8];
  ImuState_t imu;
  uint32_t imu_valid_frame_count;
  uint32_t imu_checksum_error_count;
  uint32_t imu_overflow_count;
  PiTargetState_t pi_target;
  /* KEY1 使用“按下并稳定松开”产生一次启动事件。 */
  bool key_raw_pressed;
  bool key_stable_pressed;
  bool key_start_pending;
  uint32_t key_press_count;
  uint32_t key_start_count;
  /* 以下字段只在 DEBUG_FORWARD_DEMO_ENABLE=1 时拥有电机控制权。 */
  bool forward_active;
  DebugForwardPhase_t forward_phase;
  uint16_t forward_delta_us;
  uint32_t forward_start_tick_ms;
  uint32_t forward_run_count;
  uint32_t forward_rejected_count;
} DebugDemoState_t;

/* 在 Keil Watch 写 1 可请求旧前进演示；比赛构建默认禁用并会自动清零。 */
extern volatile uint8_t g_forward_demo_request;
/* 全局聚合视图，便于一次展开全部 8 路传感器、IMU、串口和演示状态。 */
extern DebugDemoState_t g_debug_demo_state;

/** @brief 初始化调试镜像、按键去抖状态和前进演示请求。 */
void DebugDemo_Init(uint32_t now_ms);

/** @brief 更新调试镜像；仅在显式启用时才可能执行架空轮前进演示。 */
void DebugDemo_Process(uint32_t now_ms);

#endif /* DEBUG_DEMO_H */
