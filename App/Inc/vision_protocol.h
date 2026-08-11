#ifndef VISION_PROTOCOL_H
#define VISION_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct
{
  bool target_found;
  bool wrong_target;
  uint8_t x_sign;
  uint8_t x_error;
  uint8_t y_sign;
  uint8_t y_error;
  uint8_t distance;
  uint8_t rough_direction;
  uint32_t last_rx_tick_ms;
  uint32_t valid_frame_count;
  uint32_t invalid_frame_count;
} VisionState_t;

void VisionProtocol_Init(void);
void VisionProtocol_Feed(const uint8_t *data, size_t length, uint32_t now_ms);
VisionState_t VisionProtocol_GetState(void);

#endif /* VISION_PROTOCOL_H */
