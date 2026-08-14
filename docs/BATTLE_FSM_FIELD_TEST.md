# G474 比赛 FSM 与首次场测说明

记录日期：2026-08-13。本次只在已稳定的 G474 `App/` 业务层增加比赛控制，没有重写
`motor_driver`、`sensor_driver`、`hwt101`、USART3/UART4 DMA 或协议解析。

附件 `Gedou_car2.zip` 是 STM32F407 旧工程，与当前 STM32G474CEU6 的引脚、HAL 工程和已验证底层冲突。
因此它只用于核对 `shangtai()` 和巡台的动作次序/时间初值，没有复制 F407 引脚或阻塞式实现。
当前 G474 工程实际硬件配置与本次提供的 TIM2、电机方向、STAB、USART3 和 UART4 事实一致，
未发现需要改动底层的冲突。

## A. 文件与目录变动

```text
App/
├── Inc/
│   ├── app_config.h          比赛可调宏与编译期检查
│   ├── battle_manager.h      状态、全局调试结构与入口
│   ├── battle_sensors.h      登台/边缘/掉台判据接口
│   └── heading_hold.h        可选的短时直行航向辅助
└── Src/
    ├── app.c                 按固定周期调用比赛 FSM
    ├── battle_manager.c      非阻塞比赛 FSM
    ├── battle_sensors.c      集中的 stable mask 判据
    ├── debug_demo.c          默认撤销旧 demo 的电机控制权
    └── heading_hold.c        低通、角速度积分、PD 及左右 trim

MDK-ARM/
├── Gedou_G474.uvprojx       将 3 个新 C 源文件纳入 Keil 实际构建
└── Gedou_G474.uvoptx        Watch 增加 g_battle_debug

docs/
├── BATTLE_FSM_FIELD_TEST.md  本说明
└── STM32_PI_UART_CHANGELOG.md 追加本次记录
```

## B-D. 启动流程

1. `BOOT` 期间电机保持 1500 us 中位，继承 `motor_driver` 约 2 s 安全等待。
2. 电机就绪后进入 `WAIT_START`，仍保持停止。
3. 默认 `ROBOT_START_MODE_KEY`：PB6/KEY1 稳定按下后松开才锁存启动，长按不重复触发。
4. 备用模式：在 `app_config.h` 将 `ROBOT_START_MODE` 改为
   `ROBOT_START_MODE_SENSOR_COVER`。只有 `WAIT_START` 内满足
   `(stable_mask & 0xBEU) == 0xBEU` 连续 100 ms 才启动；IN1/IN7 完全忽略。
5. `start_triggered` 只锁存一次，运行中再出现 `0xBE` 不会重启登台。

**赛规安全提醒：**发令前机器人必须保持静止。使用遮挡启动时，不要在进入
`WAIT_START` 前就保持六路遮挡；应在发令后再遮挡并完成 100 ms 确认。

## E. 车尾朝台沿的倒车登台 FSM

```text
WAIT_START
  -> CLIMB_ACCEL          朝台沿 0, 4, ... 56，每 50 ms 增加 4
  -> CLIMB_RUN            保持朝台沿 56，等待登台沿完成
  -> CLIMB_RETRY_AWAY     3 s 未完成则反向离台 15，持续 1 s 后重试
  -> CLIMB_DECEL          检测完成后继续朝台沿 56 -> 20，每 40 ms 减少 4
  -> CLIMB_SETTLE         中位 100 ms
  -> CLIMB_TURN_AROUND    台面左转 30，默认定时 427 ms，完成约 180°
  -> PATROL_FORWARD
```

场地中间是高 6 cm、无坡面的长方体平台；实车启动时车尾朝向垂直台沿。根据最新实车方向反馈，
当前 G474 的登台业务设置 `CLIMB_PLATFORM_USE_GO=1U`：`MOTION_GO` 对应实际朝台沿、车尾先上台，
退离动作自动取相反的 `MOTION_BACK`。该独立映射不改动巡台/推目标的全局动作定义。另设置
`CLIMB_TURN_AROUND_ENABLE=1U`。为严格复现 F4 已使用的
`turn_back()`，`CLIMB_TURN_USE_IMU=0U`，默认按左转 speed 30 / 427 ms 完成约 180°；只有完成
转向与标定验证后才可改用 IMU 闭环。业务 FSM 不含 `HAL_Delay` 或阻塞式等待。

## F. 从 F407 保守继承的初值

| 行为 | 初值 |
|---|---:|
| 倒车冲台加速 | 0..56，+4/50 ms |
| 单次登台 timeout | 3000 ms |
| 失败后反向离开台沿 | speed 15 / 1000 ms |
| 检测完成后继续倒车减速 | 56..20，-4/40 ms |
| 减速后稳定 | 100 ms |
| 台面 180° 转身 | 左转 speed 30 / 427 ms，默认开启 |
| 巡台前进 | speed 20 |
| 危险退避后退 | speed 30 / 500 ms |
| 90° 无 IMU 时间退化 | 365 ms |
| 重新登台前接近 | speed 10 / 200 ms |

以上全部集中在 `App/Inc/app_config.h`，不是分散魔法数。

## G. IN4/IN5 贴地判据

对比 F407 旧工程可确认，`left_bian/right_bian` 为上拉数字输入：两侧均贴地时继续登台；
任意一侧从贴地变为腾空后结束登台。G474 输入驱动已经统一成“低电平有效、mask 位 1 表示检测到”，
并结合当前实物空间映射得到：

| 状态 | `stable_detected_mask & 0x18` | 业务解释 |
|---|---:|---|
| IN4、IN5 都贴地 | `0x18` | 允许解锁登台完成检测；巡台安全 |
| IN5 腾空、IN4 贴地 | `0x08` | 登台完成；巡台左侧危险，后退后右转 |
| IN4 腾空、IN5 贴地 | `0x10` | 登台完成；巡台右侧危险，后退后左转 |
| 两侧均腾空 | `0x00` | 登台完成；巡台双侧危险，按配置选择退避方向 |

`BattleSensors_BeginClimbAttempt()` 会在每次进入 `CLIMB_ACCEL` 时清除记忆。只有本次尝试中先稳定
见到 `0x18`，`Battle_IsClimbComplete()` 才会被解锁；随后任意一位消失才返回 `true`。因此上电时
传感器已经悬空、插头松脱或尚未接触地面，均不会被误判成“已登台”。输入仍经过 5 ms 稳定去抖。

`Battle_IsReclimbRequired()` 所对应的旧 F407 ADC 掉台传感器尚未映射到 G474，故
`BATTLE_RECLIMB_*` 继续保持 `0x00`。它只影响巡台中主动重新登台，不影响上述登台完成和边缘退避。

## H. 直行纠偏

将 `HEADING_HOLD_ENABLE` 从 `0U` 改为 `1U` 启用。它只在 `PATROL_FORWARD` 中使用，优先对
`yaw_rate_dps` 做零偏修正与一阶低通，再积分短时相对航向，使用无 I 项的 PD 产生限幅左右差速。
IMU invalid/超时时自动旁路为原始开环前进。

现场调参顺序：先调 `STRAIGHT_LEFT_TRIM` / `STRAIGHT_RIGHT_TRIM`，再校正
`GYRO_YAW_RATE_BIAS_DPS`，然后从小到大调 `HEADING_KP`，最后用 `HEADING_KD` 和
`HEADING_CORRECTION_MAX` 抑制摇摆。

## I. Pi 目标闭环

12 字节帧仍为
`A5 5A 10 SEQ TYPE BEARING_LE DISTANCE_LE CONFIDENCE FLAGS CRC8`，多字节数为小端，CRC-8
poly=`0x07`、init=`0x00`。边缘危险始终高于 Pi 指令；目标在左/右时原地转向，进入 ±8° 且
Pi 连续确认稳定后才前进推进。`TARGET_AVOID`/`TARGET_OBSTACLE` 会朝目标相反方向转开；已由 Pi
接管后若串口超时则停车等待，不恢复成盲目前进。必要逻辑均有中文注释。

## Keil 构建与观察

- ARM Compiler 5.06 update 7，默认 KEY/纠偏关闭：`0 Error(s), 0 Warning(s)`。
- 隔离副本 SENSOR_COVER/纠偏开启：`0 Error(s), 0 Warning(s)`。
- 新增 C 文件均已在 Keil `Application/User/App` 组中。
- Watch 展开 `g_battle_debug`即可观察请求的全部字段。
- `FAULT` 保持中位；运动状态每个主循环刷新命令，保留原 250 ms 电机 watchdog。

本次已使用 CMSIS-DAP 将默认 KEY/纠偏关闭、倒车登台、台上定时转身配置烧录到 STM32，下载日志为
`Erase Done` / `Programming Done` / `Verify OK`。烧录后没有触发 PB6，**本次没有让轮子着地运动**。
本轮无界面 Keil 自动 Watch 脚本未按预期退出，因此不将本轮运行态 RAM/CCR 读取声称为已通过；
串口、HWT101、光电管和 1500 µs 中位的上一版真实硬件验收仍记录在
`docs/STARTUP_AND_HARDWARE_ACCEPTANCE.md`。

## J. 第一次上场测试顺序

1. **电机架空**：断电后架起四轮，再上电；确认 2 s 内 CCR1..4 均为 1500，不按键时不动。
2. **基本方向**：架空使用 KEY 模式，一人随时断电；当前 `CLIMB_PLATFORM_USE_GO=1U`，核对
   `MOTION_GO` 的四轮输出确实让车尾朝台沿运动，并确认 watchdog 停止有效。不要再仅凭枚举名
   推断车体方向。
3. **地面低速直行**：先保持 `HEADING_HOLD_ENABLE=0`，单独确认 speed 20 的方向和静态 trim 需求。
4. **非接触启动**：仍架空，切换 SENSOR_COVER；逐路观察 `stable_sensor_mask`，确认
   `0xBE` 关系、持续计时及只触发一次。发令前不要遮挡六路。
5. **贴地判据静态验证**：不驱动电机，确认两侧贴地为 `0x18`；分别抬起左/右前侧时依次看到
   `0x08` / `0x10`，同时观察 `front_left_ground`、`front_right_ground`。
6. **倒车冲台**：车尾朝 6 cm 垂直台沿，低功率、人员在断电开关旁；确认
   `climb_ground_armed` 先由 false 变 true，随后任一侧贴地信号消失才进入 `CLIMB_DECEL`。
   传感器沿只说明进入收尾阶段，不等同于已经证明四轮完全落稳，必须再观察实际落台位置。
7. **台上转向**：确认倒车减速、停车 100 ms 后才左转约 180°，转向完成后才进入巡台；
   如果车体尚未完全上台就开始转，立即断电并调整贴地传感器位置/阈值或减速收尾参数。
8. **边缘方向复核**：不运动电机，分左/右接近场地边缘，确认左侧腾空对应 IN5 位消失、
   右侧腾空对应 IN4 位消失。
9. **巡台与退避**：低速验证左危险→后退→右转、右危险→后退→左转，然后才启用直行纠偏。
10. **掉台/重新登台**：最后单独采集掉台 mask，确认不与 `0xBE` 启动混淆后，再配置
    `BATTLE_RECLIMB_*` 并验证 `RECLIMB`。

## 赛规相关必要信息

- 场地约 3.8 m × 3.8 m，中间为 2.4 m × 2.4 m、高 6 cm 的方形平台。
- 机器人需自主驶上平台；跌落后需自主定位并重新登台。
- 比赛时长 2 min，发令前必须保持静止，比赛中不允许人为有线/无线控制。
- 能量块 AprilTag 使用 Tag36H11：ID 0 中立，ID 1 蓝方，ID 2 黄方。该信息属 Pi 后续感知，本次 STM32 基础巡台不依赖它。

依据：《轮式机器人格斗A竞赛规则》。
