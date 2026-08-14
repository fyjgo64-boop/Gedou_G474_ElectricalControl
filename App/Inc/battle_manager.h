#ifndef BATTLE_MANAGER_H
#define BATTLE_MANAGER_H

#include <stdbool.h>
#include <stdint.h>
#include "pi_link_protocol.h"

typedef enum
{
  BATTLE_STATE_BOOT = 0,
  BATTLE_STATE_WAIT_START,
  BATTLE_STATE_CLIMB_ACCEL,
  BATTLE_STATE_CLIMB_RUN,
  BATTLE_STATE_CLIMB_RETRY_BACK,
  BATTLE_STATE_CLIMB_DECEL,
  BATTLE_STATE_CLIMB_SETTLE,
  BATTLE_STATE_CLIMB_TURN_AROUND,
  BATTLE_STATE_PATROL_FORWARD,
  BATTLE_STATE_ESCAPE_BACK,
  BATTLE_STATE_ESCAPE_TURN,
  BATTLE_STATE_RECLIMB,
  BATTLE_STATE_FAULT
} BattleState_t;

typedef enum
{
  BATTLE_PHASE_NONE = 0,
  BATTLE_PHASE_TURN_FAST,
  BATTLE_PHASE_TURN_SLOW,
  BATTLE_PHASE_TURN_TIMED_FALLBACK
} BattlePhase_t;

typedef enum
{
  BATTLE_PI_ACTION_NONE = 0,
  BATTLE_PI_ACTION_HOLD,
  BATTLE_PI_ACTION_TURN_LEFT,
  BATTLE_PI_ACTION_TURN_RIGHT,
  BATTLE_PI_ACTION_PUSH,
  BATTLE_PI_ACTION_AVOID_LEFT,
  BATTLE_PI_ACTION_AVOID_RIGHT
} BattlePiAction_t;

typedef struct
{
  BattleState_t battle_state;
  BattlePhase_t battle_phase;
  uint32_t state_enter_tick;
  uint8_t start_mode;
  bool start_triggered;
  bool sensor_cover_condition;
  uint32_t sensor_cover_elapsed_ms;
  uint8_t stable_sensor_mask;
  bool front_left_ground;
  bool front_right_ground;
  bool climb_ground_armed;
  uint32_t climb_attempt_count;
  uint32_t climb_elapsed_ms;
  bool imu_valid;
  float yaw_deg;
  float yaw_rate_dps;
  bool heading_hold_enabled;
  float heading_relative_deg;
  float heading_error_deg;
  float heading_yaw_rate_filtered;
  float heading_turn_correction;
  int16_t command_forward;
  int16_t command_turn;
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

extern BattleDebugState_t g_battle_debug;

void BattleManager_Init(uint32_t now_ms);
void BattleManager_Process(uint32_t now_ms);
void BattleManager_ForceFault(uint32_t now_ms);
void Battle_HandlePiTarget(const PiTargetState_t *target);

#endif /* BATTLE_MANAGER_H */
