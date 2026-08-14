#ifndef PI_LINK_PROTOCOL_H
#define PI_LINK_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Pi→STM32 正式比赛帧固定为 12 字节，不使用结构体裸传输。 */
#define PI_TARGET_FRAME_SIZE 12U

typedef enum
{
  /* 数值与树莓派 computer_sensor_interfaces/TargetInfo.msg 完全一致。 */
  PI_TARGET_NONE = 0U,
  PI_TARGET_OPPONENT = 1U,
  PI_TARGET_SCORE = 2U,
  PI_TARGET_AVOID = 3U,
  PI_TARGET_OBSTACLE = 4U
} PiTargetType_t;

typedef struct
{
  /* 最近 200 ms 内是否收到过合法帧；超时后首先清除此位。 */
  bool frame_fresh;
  /* 以下四项分别对应帧 flags 的 bit0..bit3。 */
  bool target_valid;
  bool bearing_valid;
  bool distance_valid;
  bool target_stable;
  /* 目标语义、左正右负角度、毫米距离和 0..100 置信度。 */
  PiTargetType_t target;
  int16_t bearing_deg;
  uint16_t distance_mm;
  uint8_t confidence;
  /* 最后一帧序号/tick，以及累计诊断计数器，均可在 Keil Watch 观察。 */
  uint8_t last_sequence;
  uint32_t last_rx_tick_ms;
  uint32_t valid_frame_count;
  uint32_t crc_error_count;
  uint32_t format_error_count;
  uint32_t sequence_gap_count;
} PiTargetState_t;

/** @brief 清空解析状态、半帧缓存、序号历史和全部诊断计数。 */
void PiTargetProtocol_Init(void);

/** @brief 向字节流解析器送入任意长度数据；支持分段帧和自动重新同步。 */
void PiTargetProtocol_Feed(const uint8_t *data, size_t length, uint32_t now_ms);

/** @brief 执行 200 ms 新鲜度超时处理，不删除历史诊断数据。 */
void PiTargetProtocol_Process(uint32_t now_ms);

/** @brief 返回最近一次合法目标及累计计数的快照。 */
PiTargetState_t PiTargetProtocol_GetState(void);

/**
 * @brief 指示解析器当前是否已经看见 A5 帧头候选。
 *
 * USART3 同时保留旧 0xBB 协议时，用该状态防止同一字节被两个解析器重复解释。
 */
bool PiTargetProtocol_IsCandidate(void);

#endif /* PI_LINK_PROTOCOL_H */
