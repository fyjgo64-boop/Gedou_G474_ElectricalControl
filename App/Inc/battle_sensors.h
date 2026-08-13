#ifndef BATTLE_SENSORS_H
#define BATTLE_SENSORS_H

#include <stdbool.h>

/*
 * These are the only battle-level interpretations of STAB masks. Their default
 * masks are disabled because no G474 arena evidence maps the old F407 signals.
 */
bool Battle_IsClimbComplete(void);
bool Battle_IsLeftDanger(void);
bool Battle_IsRightDanger(void);
bool Battle_IsReclimbRequired(void);

#endif /* BATTLE_SENSORS_H */
