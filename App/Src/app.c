#include "app.h"

#include "battle_manager.h"
#include "hwt101.h"
#include "debug_demo.h"
#include "motor_driver.h"
#include "sensor_driver.h"
#include "sensor_layout.h"
#include "usart.h"
#include "vision_uart.h"

/*
 * 应用层总调度器
 * --------------------------------------------------------------------------
 * main.c 只负责 HAL/时钟/外设初始化；本文件负责业务模块的初始化次序、周期调度和统一故障停车。
 * 所有 Process 函数均为非阻塞设计，时间基准统一使用 HAL_GetTick() 的无符号毫秒计数。
 */
static bool s_app_fault;

void App_Init(void)
{
  const uint32_t now_ms = HAL_GetTick();
  s_app_fault = false;

  /* 先建立只读输入快照，保证后续调试视图和状态机拿到一致的初始传感器语义。 */
  Sensor_Init(now_ms);
  SensorLayout_Update(Sensor_GetSnapshot().stable_detected_mask);
  DebugDemo_Init(now_ms);
  /*
   * 电机先进入 1500 us 安全中位；随后再启动两路串口 DMA。
   * 任意一项失败都锁存 s_app_fault，但仍初始化状态机，让它进入可观测的 FAULT 状态。
   */
  if (!Motor_InitSafe(now_ms))
  {
    s_app_fault = true;
  }
  if (!VisionUart_Init())
  {
    s_app_fault = true;
  }
  if (!Hwt101_Init())
  {
    s_app_fault = true;
  }
  BattleManager_Init(now_ms);

  if (s_app_fault)
  {
    /* 初始化失败后不允许等待按键或传感器条件重新放行。 */
    BattleManager_ForceFault(now_ms);
  }
}

void App_Process(void)
{
  const uint32_t now_ms = HAL_GetTick();
  /* 输入链：GPIO 原始值 → 去抖快照 → 物理方位语义。 */
  Sensor_Process(now_ms);
  SensorLayout_Update(Sensor_GetSnapshot().stable_detected_mask);
  /* 通信链：先从 DMA 环形缓冲解析 Pi 目标和 IMU，再刷新 Keil Watch 镜像。 */
  VisionUart_Process(now_ms);
  Hwt101_Process(now_ms);
  DebugDemo_Process(now_ms);
  /* 决策链：故障优先于比赛状态机，任何故障都会立即锁定停车。 */
  if (s_app_fault || Motor_HasFault())
  {
    BattleManager_ForceFault(now_ms);
  }
  else
  {
    BattleManager_Process(now_ms);
  }
  /* 最后维护上电中位等待和“上层停止喂命令”时的 250 ms 电机看门狗。 */
  Motor_Process(now_ms);

  if (s_app_fault || Motor_HasFault())
  {
    /* 双保险：即便状态机未来改动，函数出口仍保证故障时四路回中位。 */
    Chassis_Stop();
  }
}

bool App_HasFault(void)
{
  return s_app_fault || Motor_HasFault();
}

void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t size)
{
  /*
   * HAL ReceiveToIdle DMA 的统一回调：USART3 属于 Pi，UART4 属于 HWT101。
   * 回调仅复制 DMA 数据并重新挂接接收，不执行耗时协议解析。
   */
  if (huart == &huart3)
  {
    VisionUart_OnRxEvent(size);
  }
  else if (huart == &huart4)
  {
    Hwt101_OnRxEvent(size);
  }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  /* 分别恢复出错的接收通道，避免一个串口错误影响另一个串口。 */
  if (huart == &huart3)
  {
    VisionUart_OnError();
  }
  else if (huart == &huart4)
  {
    Hwt101_OnError();
  }
}
