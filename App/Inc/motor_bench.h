#ifndef MOTOR_BENCH_H
#define MOTOR_BENCH_H

#include <stdbool.h>
#include <stdint.h>

#define MOTOR_BENCH_NO_MOTOR 0xFFU
#define MOTOR_BENCH_ALL_MOTORS 0xFEU
#define MOTOR_BENCH_ALL_FORWARD_REQUEST 5U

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

/* Write 1..4 for one physical-forward wheel test, or 5 for all four forward. */
extern volatile uint8_t g_motor_bench_request;
/* Set true for 2 s all-forward runs starting every 5 s. */
extern volatile bool g_motor_bench_loop_enabled;
extern MotorBenchState_t g_motor_bench_state;

void MotorBench_Init(void);
void MotorBench_Process(uint32_t now_ms);

#endif /* MOTOR_BENCH_H */
