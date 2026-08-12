#include "vision_uart.h"

#include <string.h>
#include "app_config.h"
#include "pi_link_protocol.h"
#include "usart.h"
#include "vision_protocol.h"

static uint8_t s_dma_buffer[VISION_RX_DMA_SIZE];
static uint8_t s_ring[VISION_RX_RING_SIZE];
static volatile uint16_t s_head;
static volatile uint16_t s_tail;
static volatile uint32_t s_overflow_count;

static bool VisionUart_StartReceive(void)
{
  if (HAL_UARTEx_ReceiveToIdle_DMA(&huart3, s_dma_buffer, sizeof(s_dma_buffer)) != HAL_OK)
  {
    return false;
  }
  __HAL_DMA_DISABLE_IT(huart3.hdmarx, DMA_IT_HT);
  return true;
}

bool VisionUart_Init(void)
{
  s_head = 0U;
  s_tail = 0U;
  s_overflow_count = 0U;
  VisionProtocol_Init();
  PiTargetProtocol_Init();
  if (huart3.Init.BaudRate != VISION_UART_BAUD)
  {
    return false;
  }
  return VisionUart_StartReceive();
}

void VisionUart_OnRxEvent(uint16_t size)
{
  uint16_t index;
  if (size > (uint16_t)sizeof(s_dma_buffer))
  {
    size = (uint16_t)sizeof(s_dma_buffer);
  }

  for (index = 0U; index < size; ++index)
  {
    const uint16_t next = (uint16_t)((s_head + 1U) % VISION_RX_RING_SIZE);
    if (next == s_tail)
    {
      ++s_overflow_count;
      break;
    }
    s_ring[s_head] = s_dma_buffer[index];
    s_head = next;
  }
  (void)VisionUart_StartReceive();
}

void VisionUart_OnError(void)
{
  (void)HAL_UART_AbortReceive(&huart3);
  (void)VisionUart_StartReceive();
}

void VisionUart_Process(uint32_t now_ms)
{
  uint8_t chunk[32];
  size_t count = 0U;

  while ((s_tail != s_head) && (count < sizeof(chunk)))
  {
    chunk[count++] = s_ring[s_tail];
    s_tail = (uint16_t)((s_tail + 1U) % VISION_RX_RING_SIZE);
  }
  if (count > 0U)
  {
    size_t index;
    for (index = 0U; index < count; ++index)
    {
      const bool pi_candidate_before = PiTargetProtocol_IsCandidate();
      PiTargetProtocol_Feed(&chunk[index], 1U, now_ms);
      if (!pi_candidate_before && !PiTargetProtocol_IsCandidate())
      {
        VisionProtocol_Feed(&chunk[index], 1U, now_ms);
      }
    }
  }

  PiTargetProtocol_Process(now_ms);
}

uint32_t VisionUart_GetOverflowCount(void)
{
  return s_overflow_count;
}
