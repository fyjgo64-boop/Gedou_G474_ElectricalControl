#include "vision_protocol.h"

#include <string.h>
#include "app_config.h"
#include "pi_link_protocol.h"

#define VISION_FRAME_HEADER 0xBBU
#define VISION_TYPE_PRECISE 0x01U
#define VISION_TYPE_ROUGH   0x02U

/*
 * USART3 协议解析
 * --------------------------------------------------------------------------
 * 同一串口保留两种协议：
 * 1. 旧 0xBB 固定 7 字节视觉帧，只为兼容历史工具；
 * 2. 正式 A5 5A 10 固定 12 字节 TARGET_INFO，由树莓派融合节点以 50 Hz 发送。
 * 两种协议都按字节流组帧，不依赖 DMA 回调恰好落在帧边界。
 */
static VisionState_t s_state;
static uint8_t s_frame[VISION_FRAME_SIZE];
static uint8_t s_frame_index;

static void VisionProtocol_ParseFrame(uint32_t now_ms)
{
  /* 旧帧无 CRC，只接受已知帧头和精确/粗略两种类型。 */
  if ((s_frame[0] != VISION_FRAME_HEADER) ||
      ((s_frame[1] != VISION_TYPE_PRECISE) && (s_frame[1] != VISION_TYPE_ROUGH)))
  {
    ++s_state.invalid_frame_count;
    return;
  }

  if (s_frame[1] == VISION_TYPE_PRECISE)
  {
    /* 精确帧：符号与误差分字节传输；FF FF 表示未找到正确目标。 */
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
    /* 粗略方向只允许 1..8，0xFF 表示无方向。 */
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
      /* 未处于组帧状态时丢弃所有非 0xBB 字节。 */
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

#define PI_TARGET_HEADER_0       0xA5U
#define PI_TARGET_HEADER_1       0x5AU
#define PI_TARGET_TYPE_INFO      0x10U
#define PI_TARGET_CRC_DATA_SIZE 11U
#define PI_TARGET_FLAG_VALID     0x01U
#define PI_TARGET_FLAG_BEARING   0x02U
#define PI_TARGET_FLAG_DISTANCE  0x04U
#define PI_TARGET_FLAG_STABLE    0x08U
#define PI_TARGET_FLAGS_MASK     0x0FU

/*
 * 12 字节 TARGET_INFO 帧（全部整数均按小端序）：
 * [0] A5, [1] 5A, [2] 10, [3] sequence, [4] target,
 * [5..6] bearing_deg(int16，左正右负), [7..8] distance_mm(uint16),
 * [9] confidence(0..100), [10] flags, [11] CRC-8/SMBUS。
 * CRC 覆盖字节 0..10，poly=0x07、init=0x00、无反射、无异或输出。
 */
static PiTargetState_t s_pi_target_state;
static uint8_t s_pi_target_frame[PI_TARGET_FRAME_SIZE];
static uint8_t s_pi_target_frame_index;
static bool s_pi_target_candidate;
static bool s_pi_target_has_sequence;

static uint8_t PiTargetProtocol_Crc8(const uint8_t *data, size_t length)
{
  uint8_t crc = 0x00U;
  size_t index;

  for (index = 0U; index < length; ++index)
  {
    uint8_t bit;
    /* CRC-8/SMBUS 逐字节、逐最高位计算，便于与 Pi 固定测试向量一致。 */
    crc ^= data[index];
    for (bit = 0U; bit < 8U; ++bit)
    {
      crc = ((crc & 0x80U) != 0U) ?
        (uint8_t)((crc << 1U) ^ 0x07U) : (uint8_t)(crc << 1U);
    }
  }
  return crc;
}

static void PiTargetProtocol_ParseFrame(uint32_t now_ms)
{
  /* 显式移位读取小端字段，避免结构体对齐、编译器 packing 和 CPU 类型大小差异。 */
  const uint8_t sequence = s_pi_target_frame[3];
  const uint8_t target = s_pi_target_frame[4];
  const int16_t bearing = (int16_t)((uint16_t)s_pi_target_frame[5] |
    ((uint16_t)s_pi_target_frame[6] << 8U));
  const uint16_t distance = (uint16_t)s_pi_target_frame[7] |
    ((uint16_t)s_pi_target_frame[8] << 8U);
  const uint8_t confidence = s_pi_target_frame[9];
  const uint8_t flags = s_pi_target_frame[10];

  /* 先验 CRC；CRC 错误帧绝不更新目标、序号或最后接收 tick。 */
  if (s_pi_target_frame[11] !=
      PiTargetProtocol_Crc8(s_pi_target_frame, PI_TARGET_CRC_DATA_SIZE))
  {
    ++s_pi_target_state.crc_error_count;
    return;
  }
  /* 再验语义范围和保留位，阻止合法 CRC 包裹的非法控制量进入状态机。 */
  if ((s_pi_target_frame[2] != PI_TARGET_TYPE_INFO) ||
      (target > (uint8_t)PI_TARGET_OBSTACLE) ||
      (confidence > 100U) || ((flags & (uint8_t)~PI_TARGET_FLAGS_MASK) != 0U) ||
      (((flags & PI_TARGET_FLAG_BEARING) != 0U) &&
       ((bearing < -180) || (bearing > 180))))
  {
    ++s_pi_target_state.format_error_count;
    return;
  }

  if (s_pi_target_has_sequence &&
      (sequence != (uint8_t)(s_pi_target_state.last_sequence + 1U)))
  {
    /* 序号为 uint8 自然回绕；间隙只做诊断，不拒绝当前完整合法帧。 */
    ++s_pi_target_state.sequence_gap_count;
  }
  s_pi_target_has_sequence = true;
  s_pi_target_state.frame_fresh = true;
  s_pi_target_state.target_valid = (flags & PI_TARGET_FLAG_VALID) != 0U;
  s_pi_target_state.bearing_valid = (flags & PI_TARGET_FLAG_BEARING) != 0U;
  s_pi_target_state.distance_valid = (flags & PI_TARGET_FLAG_DISTANCE) != 0U;
  s_pi_target_state.target_stable = (flags & PI_TARGET_FLAG_STABLE) != 0U;
  s_pi_target_state.target = (PiTargetType_t)target;
  s_pi_target_state.bearing_deg = bearing;
  s_pi_target_state.distance_mm = distance;
  s_pi_target_state.confidence = confidence;
  s_pi_target_state.last_sequence = sequence;
  s_pi_target_state.last_rx_tick_ms = now_ms;
  ++s_pi_target_state.valid_frame_count;
}

void PiTargetProtocol_Init(void)
{
  memset(&s_pi_target_state, 0, sizeof(s_pi_target_state));
  memset(s_pi_target_frame, 0, sizeof(s_pi_target_frame));
  s_pi_target_frame_index = 0U;
  s_pi_target_candidate = false;
  s_pi_target_has_sequence = false;
}

void PiTargetProtocol_Feed(const uint8_t *data, size_t length, uint32_t now_ms)
{
  size_t index;

  if (data == NULL)
  {
    return;
  }

  for (index = 0U; index < length; ++index)
  {
    const uint8_t byte = data[index];
    if (s_pi_target_frame_index == 0U)
    {
      /* 空闲态只接受第一个帧头 A5。 */
      if (byte == PI_TARGET_HEADER_0)
      {
        s_pi_target_frame[0] = byte;
        s_pi_target_frame_index = 1U;
        s_pi_target_candidate = true;
      }
      continue;
    }

    if (s_pi_target_frame_index == 1U)
    {
      /* 第二字节不是 5A 时重新同步；连续 A5 保留为新的帧头候选。 */
      if (byte == PI_TARGET_HEADER_1)
      {
        s_pi_target_frame[1] = byte;
        s_pi_target_frame_index = 2U;
      }
      else if (byte == PI_TARGET_HEADER_0)
      {
        s_pi_target_frame[0] = byte;
      }
      else
      {
        s_pi_target_frame_index = 0U;
        s_pi_target_candidate = false;
      }
      continue;
    }

    s_pi_target_frame[s_pi_target_frame_index++] = byte;
    if (s_pi_target_frame_index == PI_TARGET_FRAME_SIZE)
    {
      PiTargetProtocol_ParseFrame(now_ms);
      /* 完整帧末字节若恰好是 A5，可直接作为下一帧候选，缩短重新同步时间。 */
      s_pi_target_frame_index = (byte == PI_TARGET_HEADER_0) ? 1U : 0U;
      s_pi_target_candidate = (s_pi_target_frame_index == 1U);
      if (s_pi_target_frame_index == 1U)
      {
        s_pi_target_frame[0] = byte;
      }
    }
  }
}

void PiTargetProtocol_Process(uint32_t now_ms)
{
  if (s_pi_target_state.frame_fresh &&
      ((uint32_t)(now_ms - s_pi_target_state.last_rx_tick_ms) >
       PI_TARGET_TIMEOUT_MS))
  {
    /* 超时只撤销“新鲜/有效”，保留最后测量和错误计数供现场诊断。 */
    s_pi_target_state.frame_fresh = false;
    s_pi_target_state.target_valid = false;
  }
}

PiTargetState_t PiTargetProtocol_GetState(void)
{
  return s_pi_target_state;
}

bool PiTargetProtocol_IsCandidate(void)
{
  return s_pi_target_candidate;
}
