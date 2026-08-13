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

## E. 倒车登台 FSM

```text
WAIT_START
  -> CLIMB_ACCEL          倒车 0, 4, ... 56，每 50 ms 增加 4
  -> CLIMB_RUN            保持倒车 56，等待登台完成
  -> CLIMB_RETRY_FORWARD  3 s 未完成则前进 15，持续 1 s 后重试
  -> CLIMB_DECEL          完成后倒车 56 -> 20，每 40 ms 减少 4
  -> CLIMB_SETTLE         中位 100 ms
  -> CLIMB_TURN_AROUND    左转约 180°，接近目标时减速
  -> PATROL_FORWARD
```

转向优先使用 HWT101 的短时相对 yaw，左转角增大、右转角减小。IMU 无效时自动退化为时间转向；
两条路径都有最大时间限制，不会永久卡在 TURN。业务 FSM 不含 `HAL_Delay` 或阻塞式等待。

## F. 从 F407 保守继承的初值

| 行为 | 初值 |
|---|---:|
| 倒车登台加速 | 0..56，+4/50 ms |
| 单次登台 timeout | 3000 ms |
| 失败后前进重试 | speed 15 / 1000 ms |
| 成功后减速 | 56..20，-4/40 ms |
| 减速后稳定 | 100 ms |
| 180° 无 IMU 时间退化 | 427 ms |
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

## I. Pi 协议保持不变

`pi_link_protocol.h`、`vision_protocol.c`、`vision_uart.c` 本次未修改。12 字节帧仍为
`A5 5A 10 SEQ TYPE BEARING_LE DISTANCE_LE CONFIDENCE FLAGS CRC8`，多字节数为小端，CRC-8
poly=`0x07`、init=`0x00`。Pi 目标只写入 `g_battle_debug` 供观察，不直接控制电机；
Pi 超时也不会使 STM32 进入 `FAULT`。

## Keil 构建与观察

- ARM Compiler 5.06 update 7，默认 KEY/纠偏关闭：`0 Error(s), 0 Warning(s)`。
- 隔离副本 SENSOR_COVER/纠偏开启：`0 Error(s), 0 Warning(s)`。
- 新增 C 文件均已在 Keil `Application/User/App` 组中。
- Watch 展开 `g_battle_debug`即可观察请求的全部字段。
- `FAULT` 保持中位；运动状态每个主循环刷新命令，保留原 250 ms 电机 watchdog。

提交前验收已使用 CMSIS-DAP 将默认 KEY/纠偏关闭配置烧录到 STM32，下载日志为
`Programming Done` / `Verify OK`。烧录后没有触发 PB6，**本次没有让轮子着地运动**。
本轮无界面 Keil 自动 Watch 脚本未按预期退出，因此不将本轮运行态 RAM/CCR 读取声称为已通过；
串口、HWT101、光电管和 1500 µs 中位的上一版真实硬件验收仍记录在
`docs/STARTUP_AND_HARDWARE_ACCEPTANCE.md`。

## J. 第一次上场测试顺序

1. **电机架空**：断电后架起四轮，再上电；确认 2 s 内 CCR1..4 均为 1500，不按键时不动。
2. **基本方向**：架空使用 KEY 模式，一人随时断电；核对倒车登台时 M1..M4 方向与
   `{+,+,-,-}` 前进矩阵的反向一致，watchdog 停止有效。
3. **地面低速直行**：先保持 `HEADING_HOLD_ENABLE=0`，单独确认 speed 20 的方向和静态 trim 需求。
4. **非接触启动**：仍架空，切换 SENSOR_COVER；逐路观察 `stable_sensor_mask`，确认
   `0xBE` 关系、持续计时及只触发一次。发令前不要遮挡六路。
5. **贴地判据静态验证**：不驱动电机，确认两侧贴地为 `0x18`；分别抬起左/右前侧时依次看到
   `0x08` / `0x10`，同时观察 `front_left_ground`、`front_right_ground`。
6. **倒车登台**：低功率、人员在断电开关旁，确认 `climb_ground_armed` 先由 false 变 true，
   随后一侧腾空才进入 `CLIMB_DECEL`；再调加速/超时。
7. **180° 转身**：先看 `imu_valid` 与 yaw 正负，再调 target/slowdown/tolerance/timeout；拔掉 IMU 时必须按
   427 ms 时间方案退出，不能卡死。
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
