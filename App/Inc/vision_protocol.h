#ifndef VISION_PROTOCOL_H
#define VISION_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct
{
  /* 以下字段属于保留的旧 0xBB 视觉协议，不是当前 12 字节比赛协议。 */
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

/** @brief 清空旧协议状态和固定 7 字节组帧缓存。 */
void VisionProtocol_Init(void);

/** @brief 解析旧 0xBB 字节流；仅用于兼容已有上位机，不控制当前比赛决策。 */
void VisionProtocol_Feed(const uint8_t *data, size_t length, uint32_t now_ms);

/** @brief 返回旧协议最近状态的副本。 */
VisionState_t VisionProtocol_GetState(void);

#endif /* VISION_PROTOCOL_H */
