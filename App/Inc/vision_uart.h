#ifndef VISION_UART_H
#define VISION_UART_H

#include <stdbool.h>
#include <stdint.h>

bool VisionUart_Init(void);
void VisionUart_Process(uint32_t now_ms);
void VisionUart_OnRxEvent(uint16_t size);
void VisionUart_OnError(void);
uint32_t VisionUart_GetOverflowCount(void);
uint32_t VisionUart_GetTxErrorCount(void);

#endif /* VISION_UART_H */
