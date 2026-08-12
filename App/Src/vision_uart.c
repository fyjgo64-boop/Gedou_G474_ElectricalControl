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
static uint32_t s_tx_error_count;
static uint8_t s_reply[PI_LINK_FRAME_SIZE];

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
  s_tx_error_count = 0U;
  VisionProtocol_Init();
  PiLinkProtocol_Init();
  memset(s_reply, 0, sizeof(s_reply));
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
      const bool pi_candidate_before = PiLinkProtocol_IsCandidate();
      PiLinkProtocol_Feed(&chunk[index], 1U, now_ms);
      if (!pi_candidate_before && !PiLinkProtocol_IsCandidate())
      {
        VisionProtocol_Feed(&chunk[index], 1U, now_ms);
      }
    }
  }

  PiLinkProtocol_Process(now_ms);

  {
    PiLinkRequest_t request;
    if (PiLinkProtocol_TakeRequest(&request))
    {
      s_reply[0] = 0xA5U;
      s_reply[1] = 0x01U;
      s_reply[2] = 0x81U;
      s_reply[3] = request.frame[3];
      s_reply[4] = request.frame[4];
      s_reply[5] = 0U;
      {
        uint16_t crc = 0xFFFFU;
        size_t frame_index;
        for (frame_index = 0U; frame_index < 6U; ++frame_index)
        {
          uint8_t bit;
          crc ^= (uint16_t)s_reply[frame_index] << 8U;
          for (bit = 0U; bit < 8U; ++bit)
          {
            crc = ((crc & 0x8000U) != 0U) ?
              (uint16_t)((crc << 1U) ^ 0x1021U) : (uint16_t)(crc << 1U);
          }
        }
        s_reply[6] = (uint8_t)(crc & 0xFFU);
        s_reply[7] = (uint8_t)(crc >> 8U);
      }
      if (HAL_UART_Transmit(&huart3, s_reply, sizeof(s_reply), 10U) != HAL_OK)
      {
        ++s_tx_error_count;
      }
      else
      {
        PiLinkProtocol_ConfirmReply();
      }
    }
  }
}

uint32_t VisionUart_GetOverflowCount(void)
{
  return s_overflow_count;
}

uint32_t VisionUart_GetTxErrorCount(void)
{
  return s_tx_error_count;
}
