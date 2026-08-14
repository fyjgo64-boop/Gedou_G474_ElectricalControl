#ifndef BATTLE_MANAGER_H
#define BATTLE_MANAGER_H

#include <stdbool.h>
#include <stdint.h>
#include "pi_link_protocol.h"

typedef enum
{
  /* 上电安全等待：电机只输出中位。 */
  BATTLE_STATE_BOOT = 0,
  /* 等待 KEY1 或遮挡式启动条件，始终停车。 */
  BATTLE_STATE_WAIT_START,
  /* 车尾朝 6 cm 垂直台沿倒车登台：阶梯加速、恒速检测、失败前移、减速和稳定。 */
  BATTLE_STATE_CLIMB_ACCEL,
  BATTLE_STATE_CLIMB_RUN,
  BATTLE_STATE_CLIMB_RETRY_FORWARD,
  BATTLE_STATE_CLIMB_DECEL,
  BATTLE_STATE_CLIMB_SETTLE,
  /* 倒车登台后原地左转约 180°，使车头重新朝向台内。 */
  BATTLE_STATE_CLIMB_TURN_AROUND,
  /* 台上巡逻与 Pi 目标控制共享此状态，边缘保护优先级最高。 */
  BATTLE_STATE_PATROL_FORWARD,
  /* 发现边缘后先后退，再向危险侧相反方向转弯。 */
  BATTLE_STATE_ESCAPE_BACK,
  BATTLE_STATE_ESCAPE_TURN,
  BATTLE_STATE_RECLIMB,
  /* 任一关键命令失败后的锁存停车状态。 */
  BATTLE_STATE_FAULT
} BattleState_t;

typedef enum
{
  /* 转弯子阶段用于 Keil Watch 判断当前使用 IMU 还是时间回退。 */
  BATTLE_PHASE_NONE = 0,
  BATTLE_PHASE_TURN_FAST,
  BATTLE_PHASE_TURN_SLOW,
  BATTLE_PHASE_TURN_TIMED_FALLBACK
} BattlePhase_t;

typedef enum
{
  /* Pi 语义转换后的本周期底盘动作；NONE 表示 Pi 不接管巡逻。 */
  BATTLE_PI_ACTION_NONE = 0,
  /* HOLD 会主动输出停车，防止未确认/失联后盲目前进。 */
  BATTLE_PI_ACTION_HOLD,
  BATTLE_PI_ACTION_TURN_LEFT,
  BATTLE_PI_ACTION_TURN_RIGHT,
  BATTLE_PI_ACTION_PUSH,
  BATTLE_PI_ACTION_AVOID_LEFT,
  BATTLE_PI_ACTION_AVOID_RIGHT
} BattlePiAction_t;

typedef struct
{
  /* 状态机主状态、转弯子阶段和进入状态的毫秒 tick。 */
  BattleState_t battle_state;
  BattlePhase_t battle_phase;
  uint32_t state_enter_tick;
  /* 启动来源及遮挡式启动的持续时间诊断。 */
  uint8_t start_mode;
  bool start_triggered;
  bool sensor_cover_condition;
  uint32_t sensor_cover_elapsed_ms;
  /* 去抖传感器语义和登台沿检测状态。 */
  uint8_t stable_sensor_mask;
  bool front_left_ground;
  bool front_right_ground;
  bool climb_ground_armed;
  uint32_t climb_attempt_count;
  uint32_t climb_elapsed_ms;
  /* IMU 与可选直行航向保持内部量。 */
  bool imu_valid;
  float yaw_deg;
  float yaw_rate_dps;
  bool heading_hold_enabled;
  float heading_relative_deg;
  float heading_error_deg;
  float heading_yaw_rate_filtered;
  float heading_turn_correction;
  /* 最终抽象命令：forward 正前负后，turn 正左负右。 */
  int16_t command_forward;
  int16_t command_turn;
  /* Pi TARGET_INFO 的有效性、锁存、安全动作和原始测量。 */
  bool pi_frame_fresh;
  bool pi_target_valid;
  bool pi_target_stable;
  bool pi_control_latched;
  PiTargetType_t pi_target;
  BattlePiAction_t pi_action;
  int16_t pi_bearing_deg;
  uint16_t pi_distance_mm;
  uint8_t pi_confidence;
} BattleDebugState_t;

/* 全局调试镜像：Keil Watch 展开它即可观察整套比赛决策。 */
extern BattleDebugState_t g_battle_debug;

/** @brief 初始化比赛状态机；初态为 BOOT，不会立即驱动车轮。 */
void BattleManager_Init(uint32_t now_ms);

/** @brief 执行一次非阻塞状态机，必须由 App_Process() 高频调用。 */
void BattleManager_Process(uint32_t now_ms);

/** @brief 从任意状态进入 FAULT 并立即输出停车。 */
void BattleManager_ForceFault(uint32_t now_ms);

/**
 * @brief 将 Pi 目标帧转换为转向、推进、避让、停车或不接管动作。
 *
 * 该函数只产生动作语义；真正电机命令只在 PATROL_FORWARD 且边缘安全时执行。
 */
void Battle_HandlePiTarget(const PiTargetState_t *target);

#endif /* BATTLE_MANAGER_H */
