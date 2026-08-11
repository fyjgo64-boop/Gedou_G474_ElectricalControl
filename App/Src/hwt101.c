#include "hwt101.h"

#include <string.h>
#include "app_config.h"
#include "usart.h"

static uint8_t s_dma_buffer[HWT101_RX_DMA_SIZE];
static uint8_t s_ring[HWT101_RX_RING_SIZE];
static volatile uint16_t s_head;
static volatile uint16_t s_tail;
static volatile uint32_t s_overflow_count;
static ImuState_t s_state;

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
  memset(&s_state, 0, sizeof(s_state));
  /* Parsing intentionally remains disabled until the exact HWT101 frame format is confirmed. */
  if (huart4.Init.BaudRate != HWT101_UART_BAUD_PLACEHOLDER)
  {
    return false;
  }
  return Hwt101_StartReceive();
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

size_t Hwt101_ReadRaw(uint8_t *destination, size_t capacity)
{
  size_t count = 0U;
  if (destination == NULL)
  {
    return 0U;
  }
  while ((s_tail != s_head) && (count < capacity))
  {
    destination[count++] = s_ring[s_tail];
    s_tail = (uint16_t)((s_tail + 1U) % HWT101_RX_RING_SIZE);
  }
  return count;
}

ImuState_t Hwt101_GetState(void)
{
  return s_state;
}

uint32_t Hwt101_GetOverflowCount(void)
{
  return s_overflow_count;
}
