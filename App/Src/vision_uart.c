#include "vision_uart.h"

#include <string.h>
#include "app_config.h"
#include "pi_link_protocol.h"
#include "usart.h"
#include "vision_protocol.h"

/*
 * Pi 串口接收搬运层
 * --------------------------------------------------------------------------
 * USART3 使用 HAL ReceiveToIdle DMA 接收到 64 B 临时块；中断回调只复制到 128 B 环形缓冲，
 * 主循环再以小块逐字节喂给协议解析器。这样中断时间短，且协议处理不依赖 DMA 分块边界。
 */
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
  /* IDLE/传输完成已足够；关闭半传输中断可减少高频无意义回调。 */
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
  /* 防止 CubeMX 波特率被误改后仍继续接收并产生大量伪帧。 */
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
      /* 满环形缓冲采用“保留旧数据、丢弃本 DMA 块剩余字节”的策略，并记录次数。 */
      ++s_overflow_count;
      break;
    }
    s_ring[s_head] = s_dma_buffer[index];
    s_head = next;
  }
  /* DMA 为 NORMAL 模式，每次 IDLE/完成事件后都必须重新挂接。 */
  (void)VisionUart_StartReceive();
}

void VisionUart_OnError(void)
{
  /* 清除 HAL 当前接收状态后立即恢复；环形缓冲中的既有完整数据仍可解析。 */
  (void)HAL_UART_AbortReceive(&huart3);
  (void)VisionUart_StartReceive();
}

void VisionUart_Process(uint32_t now_ms)
{
  uint8_t chunk[32];
  size_t count = 0U;

  /* 每轮最多处理 32 B，限制单次主循环耗时，同时不会阻塞其他安全任务。 */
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
      /*
       * A5 候选期间字节只交给正式协议；只有该字节前后都不处于 A5 候选时，
       * 才同时交给旧 0xBB 解析器，避免一个 TARGET_INFO 被旧协议误识别。
       */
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
