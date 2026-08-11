#include "vision_protocol.h"

#include <string.h>
#include "app_config.h"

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
