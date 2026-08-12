#ifndef PI_LINK_PROTOCOL_H
#define PI_LINK_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PI_LINK_FRAME_SIZE 8U

typedef struct
{
  bool connected;
  uint16_t last_sequence;
  uint32_t last_rx_tick_ms;
  uint32_t valid_ping_count;
  uint32_t crc_error_count;
  uint32_t format_error_count;
  uint32_t reply_count;
} PiLinkState_t;

typedef struct
{
  uint8_t frame[PI_LINK_FRAME_SIZE];
  uint32_t received_tick_ms;
} PiLinkRequest_t;

void PiLinkProtocol_Init(void);
void PiLinkProtocol_Feed(const uint8_t *data, size_t length, uint32_t now_ms);
void PiLinkProtocol_Process(uint32_t now_ms);
bool PiLinkProtocol_TakeRequest(PiLinkRequest_t *request);
void PiLinkProtocol_ConfirmReply(void);
PiLinkState_t PiLinkProtocol_GetState(void);
bool PiLinkProtocol_IsCandidate(void);

#endif /* PI_LINK_PROTOCOL_H */
