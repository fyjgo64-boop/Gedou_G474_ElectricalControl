#include "hwt101.h"

#include <string.h>
#include "app_config.h"
#include "usart.h"

static uint8_t s_dma_buffer[HWT101_RX_DMA_SIZE];
static uint8_t s_ring[HWT101_RX_RING_SIZE];
static volatile uint16_t s_head;
static volatile uint16_t s_tail;
static volatile uint32_t s_overflow_count;
/* External linkage keeps these live values visible from any Keil debug context. */
ImuState_t g_hwt101_state;
static uint8_t s_frame[HWT101_FRAME_SIZE];
static uint8_t s_frame_index;
uint32_t g_hwt101_valid_frame_count;
static uint32_t s_checksum_error_count;

#define HWT101_HEADER_BYTE              0x55U
#define HWT101_ANGULAR_VELOCITY_FRAME   0x52U
#define HWT101_ANGLE_FRAME              0x53U

static int16_t Hwt101_ReadInt16Le(const uint8_t *bytes)
{
  return (int16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8U));
}

static bool Hwt101_ChecksumIsValid(const uint8_t *frame)
{
  uint8_t checksum = 0U;
  uint8_t index;
  for (index = 0U; index < (HWT101_FRAME_SIZE - 1U); ++index)
  {
    checksum = (uint8_t)(checksum + frame[index]);
  }
  return checksum == frame[HWT101_FRAME_SIZE - 1U];
}

static void Hwt101_DecodeFrame(uint32_t now_ms)
{
  const int16_t calibrated_x = Hwt101_ReadInt16Le(&s_frame[2]);
  const int16_t calibrated_y = Hwt101_ReadInt16Le(&s_frame[4]);
  const int16_t calibrated_z = Hwt101_ReadInt16Le(&s_frame[6]);

  if (s_frame[1] == HWT101_ANGULAR_VELOCITY_FRAME)
  {
    g_hwt101_state.roll_rate_dps = ((float)calibrated_x * 2000.0F) / 32768.0F;
    g_hwt101_state.pitch_rate_dps = ((float)calibrated_y * 2000.0F) / 32768.0F;
    g_hwt101_state.yaw_rate_dps = ((float)calibrated_z * 2000.0F) / 32768.0F;
    g_hwt101_state.last_rate_update_tick_ms = now_ms;
  }
  else if (s_frame[1] == HWT101_ANGLE_FRAME)
  {
    g_hwt101_state.roll_deg = ((float)calibrated_x * 180.0F) / 32768.0F;
    g_hwt101_state.pitch_deg = ((float)calibrated_y * 180.0F) / 32768.0F;
    g_hwt101_state.yaw_deg = ((float)calibrated_z * 180.0F) / 32768.0F;
    g_hwt101_state.last_angle_update_tick_ms = now_ms;
    g_hwt101_state.valid = true;
  }
}

static void Hwt101_ResynchronizeFrame(void)
{
  uint8_t index;
  for (index = 1U; index < HWT101_FRAME_SIZE; ++index)
  {
    if (s_frame[index] == HWT101_HEADER_BYTE)
    {
      s_frame_index = (uint8_t)(HWT101_FRAME_SIZE - index);
      memmove(s_frame, &s_frame[index], s_frame_index);
      return;
    }
  }
  s_frame_index = 0U;
}

static void Hwt101_ParseByte(uint8_t byte, uint32_t now_ms)
{
  if (s_frame_index == 0U)
  {
    if (byte != HWT101_HEADER_BYTE)
    {
      return;
    }
    s_frame[s_frame_index++] = byte;
    return;
  }

  s_frame[s_frame_index++] = byte;
  if (s_frame_index < HWT101_FRAME_SIZE)
  {
    return;
  }

  if (Hwt101_ChecksumIsValid(s_frame))
  {
    ++g_hwt101_valid_frame_count;
    Hwt101_DecodeFrame(now_ms);
    s_frame_index = 0U;
  }
  else
  {
    ++s_checksum_error_count;
    Hwt101_ResynchronizeFrame();
  }
}

static bool Hwt101_StartReceive(void)
{
  if (HAL_UARTEx_ReceiveToIdle_DMA(&huart4, s_dma_buffer, sizeof(s_dma_buffer)) != HAL_OK)
  {
    return false;
  }
  __HAL_DMA_DISABLE_IT(huart4.hdmarx, DMA_IT_HT);
  return true;
}

bool Hwt101_Init(void)
{
  s_head = 0U;
  s_tail = 0U;
  s_overflow_count = 0U;
  s_frame_index = 0U;
  g_hwt101_valid_frame_count = 0U;
  s_checksum_error_count = 0U;
  memset(&g_hwt101_state, 0, sizeof(g_hwt101_state));
  if (huart4.Init.BaudRate != HWT101_UART_BAUD)
  {
    return false;
  }
  return Hwt101_StartReceive();
}

void Hwt101_Process(uint32_t now_ms)
{
  while (s_tail != s_head)
  {
    const uint8_t byte = s_ring[s_tail];
    s_tail = (uint16_t)((s_tail + 1U) % HWT101_RX_RING_SIZE);
    Hwt101_ParseByte(byte, now_ms);
  }

  if (g_hwt101_state.valid &&
      ((uint32_t)(now_ms - g_hwt101_state.last_angle_update_tick_ms) > HWT101_DATA_TIMEOUT_MS))
  {
    g_hwt101_state.valid = false;
  }
  if ((g_hwt101_state.last_rate_update_tick_ms != 0U) &&
      ((uint32_t)(now_ms - g_hwt101_state.last_rate_update_tick_ms) > HWT101_DATA_TIMEOUT_MS))
  {
    g_hwt101_state.roll_rate_dps = 0.0F;
    g_hwt101_state.pitch_rate_dps = 0.0F;
    g_hwt101_state.yaw_rate_dps = 0.0F;
  }
}

void Hwt101_OnRxEvent(uint16_t size)
{
  uint16_t index;
  if (size > (uint16_t)sizeof(s_dma_buffer))
  {
    size = (uint16_t)sizeof(s_dma_buffer);
  }
  for (index = 0U; index < size; ++index)
  {
    const uint16_t next = (uint16_t)((s_head + 1U) % HWT101_RX_RING_SIZE);
    if (next == s_tail)
    {
      ++s_overflow_count;
      break;
    }
    s_ring[s_head] = s_dma_buffer[index];
    s_head = next;
  }
  (void)Hwt101_StartReceive();
}

void Hwt101_OnError(void)
{
  (void)HAL_UART_AbortReceive(&huart4);
  (void)Hwt101_StartReceive();
}

ImuState_t Hwt101_GetState(void)
{
  return g_hwt101_state;
}

uint32_t Hwt101_GetOverflowCount(void)
{
  return s_overflow_count;
}

uint32_t Hwt101_GetValidFrameCount(void)
{
  return g_hwt101_valid_frame_count;
}

uint32_t Hwt101_GetChecksumErrorCount(void)
{
  return s_checksum_error_count;
}
