#ifndef BATTLE_SENSORS_H
#define BATTLE_SENSORS_H

#include <stdbool.h>

/* Reset the ground-contact edge detector at the start of every climb attempt. */
void BattleSensors_BeginClimbAttempt(void);

/*
 * IN4/IN5 are the downward front-right/front-left ground sensors. A climb is
 * complete only after both have first reported ground and either later reports
 * airborne. This preserves the old F407 left_bian/right_bian transition logic.
 */
bool Battle_IsClimbComplete(void);
bool Battle_IsClimbGroundArmed(void);
bool Battle_IsLeftDanger(void);
bool Battle_IsRightDanger(void);
bool Battle_IsReclimbRequired(void);

#endif /* BATTLE_SENSORS_H */
