#ifndef BATTLE_SENSORS_H
#define BATTLE_SENSORS_H

#include <stdbool.h>

/* 每次登台尝试开始时复位“曾经双前管贴地”的沿检测锁存。 */
void BattleSensors_BeginClimbAttempt(void);

/*
 * IN4/IN5 分别是前右/前左向下光电管，mask 位 1 表示检测到台面。
 * 只有先看见两管都贴地，再看见任意一管从 1 变 0，才认为发生“贴地→腾空”的登台沿。
 * 这样可避免开机时悬空、传感器断线或单管未就绪被误判为已经登台。
 */
bool Battle_IsClimbComplete(void);

/** @brief 返回本次登台是否已经观察到 IN4+IN5 同时贴地。 */
bool Battle_IsClimbGroundArmed(void);

/** @brief IN5（前左 45°）离地时返回左侧危险。 */
bool Battle_IsLeftDanger(void);

/** @brief IN4（前右 45°）离地时返回右侧危险。 */
bool Battle_IsRightDanger(void);

/**
 * @brief 按独立掉台传感器掩码判断是否需要重新登台。
 *
 * G474 当前未映射旧 F407 的独立掉台传感器，所以默认配置恒为 false。
 */
bool Battle_IsReclimbRequired(void);

#endif /* BATTLE_SENSORS_H */
