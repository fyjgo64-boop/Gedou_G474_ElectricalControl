#ifndef PI_LINK_PROTOCOL_H
#define PI_LINK_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PI_TARGET_FRAME_SIZE 12U

typedef enum
{
  PI_TARGET_NONE = 0U,
  PI_TARGET_OPPONENT = 1U,
  PI_TARGET_SCORE = 2U,
  PI_TARGET_AVOID = 3U,
  PI_TARGET_OBSTACLE = 4U
} PiTargetType_t;

typedef struct
{
  bool frame_fresh;
  bool target_valid;
  bool bearing_valid;
  bool distance_valid;
  bool target_stable;
  PiTargetType_t target;
  int16_t bearing_deg;
  uint16_t distance_mm;
  uint8_t confidence;
  uint8_t last_sequence;
  uint32_t last_rx_tick_ms;
  uint32_t valid_frame_count;
  uint32_t crc_error_count;
  uint32_t format_error_count;
  uint32_t sequence_gap_count;
} PiTargetState_t;

void PiTargetProtocol_Init(void);
void PiTargetProtocol_Feed(const uint8_t *data, size_t length, uint32_t now_ms);
void PiTargetProtocol_Process(uint32_t now_ms);
PiTargetState_t PiTargetProtocol_GetState(void);
bool PiTargetProtocol_IsCandidate(void);

#endif /* PI_LINK_PROTOCOL_H */
