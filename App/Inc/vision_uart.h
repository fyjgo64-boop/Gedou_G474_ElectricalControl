#ifndef VISION_UART_H
#define VISION_UART_H

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief 初始化 USART3 接收链路和两个协议解析器。
 *
 * 正式链路为 Pi GPIO14 TX → STM32 PB11 USART3_RX，115200 8N1，DMA+IDLE 收包。
 */
bool VisionUart_Init(void);

/** @brief 从软件环形缓冲取数据，并优先解析 12 字节 TARGET_INFO。 */
void VisionUart_Process(uint32_t now_ms);

/** @brief HAL DMA/IDLE 接收事件回调入口；只搬运字节，不在中断中解析。 */
void VisionUart_OnRxEvent(uint16_t size);

/** @brief USART3 出错后的中止并重新挂载 DMA 接收入口。 */
void VisionUart_OnError(void);

/** @brief 返回软件环形缓冲区满导致的累计丢字节事件数。 */
uint32_t VisionUart_GetOverflowCount(void);

#endif /* VISION_UART_H */
