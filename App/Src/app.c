#include "app.h"

#include "battle_manager.h"
#include "hwt101.h"
#include "debug_demo.h"
#include "motor_driver.h"
#include "sensor_driver.h"
#include "sensor_layout.h"
#include "usart.h"
#include "vision_uart.h"

static bool s_app_fault;

void App_Init(void)
{
  const uint32_t now_ms = HAL_GetTick();
  s_app_fault = false;

  Sensor_Init(now_ms);
  SensorLayout_Update(Sensor_GetSnapshot().stable_detected_mask);
  DebugDemo_Init(now_ms);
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
    BattleManager_ForceFault(now_ms);
  }
}

void App_Process(void)
{
  const uint32_t now_ms = HAL_GetTick();
  Sensor_Process(now_ms);
  SensorLayout_Update(Sensor_GetSnapshot().stable_detected_mask);
  VisionUart_Process(now_ms);
  Hwt101_Process(now_ms);
  DebugDemo_Process(now_ms);
  if (s_app_fault || Motor_HasFault())
  {
    BattleManager_ForceFault(now_ms);
  }
  else
  {
    BattleManager_Process(now_ms);
  }
  Motor_Process(now_ms);

  if (s_app_fault || Motor_HasFault())
  {
    Chassis_Stop();
  }
}

bool App_HasFault(void)
{
  return s_app_fault || Motor_HasFault();
}

void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t size)
{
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
  if (huart == &huart3)
  {
    VisionUart_OnError();
  }
  else if (huart == &huart4)
  {
    Hwt101_OnError();
  }
}
