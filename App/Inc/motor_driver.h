#ifndef MOTOR_DRIVER_H
#define MOTOR_DRIVER_H

#include <stdbool.h>
#include <stdint.h>

typedef enum
{
  MOTOR_1 = 0,
  MOTOR_2,
  MOTOR_3,
  MOTOR_4,
  MOTOR_COUNT
} MotorId_t;

typedef enum
{
  MOTION_STOP = 0,
  MOTION_GO,
  MOTION_BACK,
  MOTION_RIGHT,
  MOTION_LEFT
} Motion_t;

bool Motor_InitSafe(uint32_t now_ms);
void Motor_Process(uint32_t now_ms);
bool Motor_SetPulseUs(MotorId_t motor, uint16_t pulse_us, uint32_t now_ms);
bool Chassis_CommandDeltaUs(Motion_t motion, uint16_t delta_us, uint32_t now_ms);
bool Chassis_CommandLegacy(Motion_t motion, uint8_t speed, uint32_t now_ms);
void Chassis_Stop(void);
bool Motor_IsReady(void);
bool Motor_HasFault(void);

#endif /* MOTOR_DRIVER_H */
