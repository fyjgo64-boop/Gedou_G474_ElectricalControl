#ifndef APP_H
#define APP_H

#include <stdbool.h>
#include <stdint.h>

void App_Init(void);
void App_Process(void);
bool App_HasFault(void);

#endif /* APP_H */
