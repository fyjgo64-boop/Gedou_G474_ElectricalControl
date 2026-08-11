#ifndef MOTOR_BENCH_H
#define MOTOR_BENCH_H

#include <stdbool.h>
#include <stdint.h>

#define MOTOR_BENCH_NO_MOTOR 0xFFU

typedef struct
{
  bool active;
  uint8_t active_motor;
  uint8_t last_completed_motor;
  uint16_t pulse_us;
  uint32_t start_tick_ms;
  uint32_t run_count;
  uint32_t rejected_count;
} MotorBenchState_t;

/* Write 1..4 to request one short M1..M4 positive-pulse test; firmware clears it. */
extern volatile uint8_t g_motor_bench_request;
/* Set true to cycle M1..M4; set false to stop scheduling new test pulses. */
extern volatile bool g_motor_bench_loop_enabled;
extern MotorBenchState_t g_motor_bench_state;

void MotorBench_Init(void);
void MotorBench_Process(uint32_t now_ms);

#endif /* MOTOR_BENCH_H */
