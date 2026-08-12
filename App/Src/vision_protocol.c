#include "vision_protocol.h"

#include <string.h>
#include "app_config.h"
#include "pi_link_protocol.h"

#define VISION_FRAME_HEADER 0xBBU
#define VISION_TYPE_PRECISE 0x01U
#define VISION_TYPE_ROUGH   0x02U

static VisionState_t s_state;
static uint8_t s_frame[VISION_FRAME_SIZE];
static uint8_t s_frame_index;

static void VisionProtocol_ParseFrame(uint32_t now_ms)
{
  if ((s_frame[0] != VISION_FRAME_HEADER) ||
      ((s_frame[1] != VISION_TYPE_PRECISE) && (s_frame[1] != VISION_TYPE_ROUGH)))
  {
    ++s_state.invalid_frame_count;
    return;
  }

  if (s_frame[1] == VISION_TYPE_PRECISE)
  {
    s_state.x_sign = s_frame[2];
    s_state.x_error = s_frame[3];
    s_state.y_sign = s_frame[4];
    s_state.y_error = s_frame[5];
    s_state.distance = s_frame[6];
    s_state.target_found = !((s_frame[2] == 0xFFU) && (s_frame[3] == 0xFFU));
    s_state.wrong_target = !s_state.target_found;
    s_state.rough_direction = 0U;
  }
  else
  {
    const uint8_t direction = s_frame[2];
    if ((direction != 0xFFU) && ((direction < 1U) || (direction > 8U)))
    {
      ++s_state.invalid_frame_count;
      return;
    }
    s_state.target_found = false;
    s_state.wrong_target = false;
    s_state.rough_direction = (direction == 0xFFU) ? 0U : direction;
  }

  s_state.last_rx_tick_ms = now_ms;
  ++s_state.valid_frame_count;
}

void VisionProtocol_Init(void)
{
  memset(&s_state, 0, sizeof(s_state));
  memset(s_frame, 0, sizeof(s_frame));
  s_frame_index = 0U;
}

void VisionProtocol_Feed(const uint8_t *data, size_t length, uint32_t now_ms)
{
  size_t index;
  if (data == NULL)
  {
    return;
  }

  for (index = 0U; index < length; ++index)
  {
    const uint8_t byte = data[index];
    if ((s_frame_index == 0U) && (byte != VISION_FRAME_HEADER))
    {
      continue;
    }
    s_frame[s_frame_index++] = byte;
    if (s_frame_index == VISION_FRAME_SIZE)
    {
      VisionProtocol_ParseFrame(now_ms);
      s_frame_index = 0U;
    }
  }
}

VisionState_t VisionProtocol_GetState(void)
{
  return s_state;
}

#define PI_LINK_HEADER        0xA5U
#define PI_LINK_VERSION       0x01U
#define PI_LINK_TYPE_PING     0x01U
#define PI_LINK_CRC_DATA_SIZE 6U

static PiLinkState_t s_pi_link_state;
static uint8_t s_pi_link_frame[PI_LINK_FRAME_SIZE];
static uint8_t s_pi_link_frame_index;
static PiLinkRequest_t s_pi_link_request;
static bool s_pi_link_request_pending;
static bool s_pi_link_candidate;

static uint16_t PiLinkProtocol_Crc16Ccitt(const uint8_t *data, size_t length)
{
  uint16_t crc = 0xFFFFU;
  size_t index;

  for (index = 0U; index < length; ++index)
  {
    uint8_t bit;
    crc ^= (uint16_t)data[index] << 8U;
    for (bit = 0U; bit < 8U; ++bit)
    {
      crc = ((crc & 0x8000U) != 0U) ?
        (uint16_t)((crc << 1U) ^ 0x1021U) : (uint16_t)(crc << 1U);
    }
  }
  return crc;
}

static void PiLinkProtocol_ParseFrame(uint32_t now_ms)
{
  const uint16_t received_crc =
    (uint16_t)s_pi_link_frame[6] | ((uint16_t)s_pi_link_frame[7] << 8U);

  if (received_crc !=
      PiLinkProtocol_Crc16Ccitt(s_pi_link_frame, PI_LINK_CRC_DATA_SIZE))
  {
    ++s_pi_link_state.crc_error_count;
    return;
  }
  if ((s_pi_link_frame[1] != PI_LINK_VERSION) ||
      (s_pi_link_frame[2] != PI_LINK_TYPE_PING))
  {
    ++s_pi_link_state.format_error_count;
    return;
  }

  memcpy(s_pi_link_request.frame, s_pi_link_frame, PI_LINK_FRAME_SIZE);
  s_pi_link_request.received_tick_ms = now_ms;
  s_pi_link_request_pending = true;
  s_pi_link_state.connected = true;
  s_pi_link_state.last_sequence =
    (uint16_t)s_pi_link_frame[3] | ((uint16_t)s_pi_link_frame[4] << 8U);
  s_pi_link_state.last_rx_tick_ms = now_ms;
  ++s_pi_link_state.valid_ping_count;
}

void PiLinkProtocol_Init(void)
{
  memset(&s_pi_link_state, 0, sizeof(s_pi_link_state));
  memset(s_pi_link_frame, 0, sizeof(s_pi_link_frame));
  memset(&s_pi_link_request, 0, sizeof(s_pi_link_request));
  s_pi_link_frame_index = 0U;
  s_pi_link_request_pending = false;
  s_pi_link_candidate = false;
}

void PiLinkProtocol_Feed(const uint8_t *data, size_t length, uint32_t now_ms)
{
  size_t index;

  if (data == NULL)
  {
    return;
  }

  for (index = 0U; index < length; ++index)
  {
    const uint8_t byte = data[index];
    if (s_pi_link_frame_index == 0U)
    {
      if (byte == PI_LINK_HEADER)
      {
        s_pi_link_frame[s_pi_link_frame_index++] = byte;
        s_pi_link_candidate = true;
      }
      continue;
    }

    s_pi_link_frame[s_pi_link_frame_index++] = byte;
    if (s_pi_link_frame_index == PI_LINK_FRAME_SIZE)
    {
      PiLinkProtocol_ParseFrame(now_ms);
      s_pi_link_frame_index = (byte == PI_LINK_HEADER) ? 1U : 0U;
      s_pi_link_candidate = (s_pi_link_frame_index == 1U);
      if (s_pi_link_frame_index == 1U)
      {
        s_pi_link_frame[0] = byte;
      }
    }
  }
}

void PiLinkProtocol_Process(uint32_t now_ms)
{
  if (s_pi_link_state.connected &&
      ((uint32_t)(now_ms - s_pi_link_state.last_rx_tick_ms) >
       PI_LINK_TIMEOUT_MS))
  {
    s_pi_link_state.connected = false;
  }
}

bool PiLinkProtocol_TakeRequest(PiLinkRequest_t *request)
{
  if ((request == NULL) || !s_pi_link_request_pending)
  {
    return false;
  }
  *request = s_pi_link_request;
  s_pi_link_request_pending = false;
  return true;
}

PiLinkState_t PiLinkProtocol_GetState(void)
{
  return s_pi_link_state;
}

bool PiLinkProtocol_IsCandidate(void)
{
  return s_pi_link_candidate;
}

void PiLinkProtocol_ConfirmReply(void)
{
  ++s_pi_link_state.reply_count;
}
