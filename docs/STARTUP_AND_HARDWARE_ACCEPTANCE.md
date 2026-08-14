# STM32G474 比赛固件使用、启动和验收说明

## 当前源码配置

- 启动方式：`ROBOT_START_MODE_KEY`，PB6/KEY1 按下后松开启动。
- 直行航向保持：`HEADING_HOLD_ENABLE=0`，第一次场测先用开环方向。
- 初始机械方向：车尾朝向高 6 cm、无坡面的长方体擂台边沿；本车实测朝台动作配置为
  `CLIMB_PLATFORM_USE_GO=1U`，即业务层使用 `MOTION_GO` 实现车尾先上台。
- 登台成功：本次尝试先稳定检测到 IN4+IN5 贴地（`0x18`），再检测到任一侧腾空。
- 登台收尾：继续按倒车方向减速、停车 100 ms，随后在台面左转约 180° 才进入巡台。
- 巡台边缘：IN5 腾空为左侧危险，IN4 腾空为右侧危险。
- 掉台后主动重新登台：`BATTLE_RECLIMB_*` 仍为 `0x00`，等待独立掉台传感器映射。
- Pi `TARGET_INFO`：有效目标控制对准/推进，禁撞目标控制转开；光电边缘保护始终优先。

> **重要：**当前倒车登台与台上转身固件已通过 CMSIS-DAP 重新 Build + Download。首次运动验证仍必须先
> 架空四轮或断开电机动力，人工依次模拟 `0x18 -> 0x08` 和 `0x18 -> 0x10`；人员保持在总电源
> 开关旁。若本次尝试从未稳定见到 `0x18`，3 s 后会沿登台反方向离开台沿 1 s 并重新尝试，
> 不会直接判定成功。

## 接线

- Raspberry Pi 5 GPIO14（pin 8，TXD0）→ STM32 PB11（USART3_RX）。
- Raspberry Pi 5 GPIO15（pin 10，RXD0）← STM32 PB10（USART3_TX，当前比赛协议不使用回传）。
- 两板 GND 必须共地；UART 均为 3.3 V，禁止接入 5 V。
- HWT101 TX → STM32 PC11（UART4_RX），HWT101 RX ← PC10（UART4_TX），115200 8N1。
- 四路电机 PWM 为 TIM2 CH1..CH4：PA0、PA1、PA2、PA3。

## STM32 编译与烧录

1. 使用 CMSIS-DAP 连接 STM32，打开 `MDK-ARM/Gedou_G474.uvprojx`。
2. 在 `App/Inc/app_config.h` 核对启动模式、场地 mask 和航向保持宏。
3. 执行 Build；只有当结果为 `0 Error(s), 0 Warning(s)` 时才下载。
4. 在 `Options for Target -> Debug` 中选择 CMSIS-DAP，在 `Utilities` 中启用同一调试器，
   然后执行 Download。日志必须出现 `Programming Done` 和 `Verify OK`。
5. 复位或重新上电后，四路 PWM 先保持 1500 µs 中位约 2 s，然后进入 `WAIT_START`。

## 日常启动和停止

1. 确认机械无卡滞、四轮方向已在架空状态确认，CMSIS-DAP 不在暂停 CPU。
2. 给 STM32、电调、HWT101 和 Pi 上电；等待至少 2 s。
3. Keil Watch 确认 `g_battle_debug.battle_state == BATTLE_STATE_WAIT_START`、
   `start_triggered=false`、`command_forward=0`、`command_turn=0`。
4. 启动 Pi 上的 ROS 2 串口节点（见下文），确认 `pi_frame_fresh` 周期变为 true。
5. 正常 KEY 模式下，比赛发令后才按下 PB6，稳定松开后开始车尾朝台沿的倒车登台 FSM。
6. 紧急停止必须断开电机/整车总电源。软件 `FAULT` 和 250 ms watchdog 是辅助保护，
   不代替物理断电。

## Keil Watch 观察

Watch 1 已加入 `g_battle_debug`，建议展开以下字段：

- `battle_state`、`battle_phase`、`state_enter_tick`；
- `start_mode`、`start_triggered`、`sensor_cover_condition`、`sensor_cover_elapsed_ms`；
- `stable_sensor_mask`、`front_left_ground`、`front_right_ground`、`climb_ground_armed`、
  `climb_attempt_count`、`climb_elapsed_ms`；
- `imu_valid`、`yaw_deg`、`yaw_rate_dps`；
- `command_forward`、`command_turn`；
- `pi_frame_fresh`、`pi_target_valid`、`pi_target_stable`、`pi_control_latched`、`pi_target`、
  `pi_action`、`pi_bearing_deg`、`pi_distance_mm`、`pi_confidence`。

还可以观察 `TIM2->CCR1..CCR4`：停止时应均为 1500。
`g_forward_demo_request` 在当前比赛构建中已禁用，写 1 不会触发电机。

## Raspberry Pi 5 启动

```bash
ssh fighter@raspberrypi.local
cd ~/ComputerSensor
./scripts/start_stm32_link.sh
docker ps --filter name=computer-sensor-stm32-link
```

检查 ROS 2 数据：

```bash
docker exec computer-sensor-stm32-link bash -lc '
  source /opt/ros/kilted/setup.bash
  source /workspaces/ComputerSensor/.cache/stm32_link_install/setup.bash
  ros2 topic echo /perception/target_info --once
  ros2 topic echo /serial/tx --once
  ros2 topic hz /serial/tx'
```

只有显式设置 `USE_TARGET_SIMULATOR=1` 时，模拟节点才发布对手、-32°、780 mm、置信度 94。
比赛启动使用 `./scripts/start_all_desktop.sh`，由摄像头/雷达融合节点接管
`/perception/target_info`；串口编码和 STM32 接收层保持不变。

## 2026-08-13 真实硬件验收结果

- Pi 5：GPIO14=`TXD0`、GPIO15=`RXD0`，`/dev/ttyAMA0` 为 115200 8N1。
- Pi ROS 2：`/serial/tx` 实测 50.002 Hz；抽样 12 字节帧字段与 CRC 正确。
- STM32 USART3：3 秒时已解析 150 个有效 `TARGET_INFO` 帧；target=1、bearing=-32、
  distance=780、confidence=94，CRC/格式/序号间隙错误均为 0。这证明数据真实经过
  Pi GPIO14 → STM32 PB11，而不是只在 ROS 内部发布。
- HWT101：3 秒内收到 300 个合法帧，checksum error=0、DMA overflow=0，`valid=true`；
  当时 yaw 约 -2.26°。陀螺仪 UART4 读取正常。
- 光电管：`raw_detected_mask=stable_detected_mask=0x38`，原始和 5 ms 去抖结果一致；
  说明 8 路 GPIO 扫描链路正常（现场被触发的是 mask `0x38` 对应通道）。
- 电机：`Motor_InitSafe` 无 fault，四路 TIM2 CCR 均为 1500 µs，未收到运动请求；
  本次验收未让车轮转动。前进方向矩阵与此前台架验证保持 `+,+,-,-`。

## 2026-08-13 比赛 FSM 固件烧录结果

- 使用 ARMCC 5.06 update 7 对完整 Keil target 执行 Rebuild：
  `0 Error(s), 0 Warning(s)`。
- 程序大小：Code=17704，RO-data=668，RW-data=132，ZI-data=3940。
- CMSIS-DAP 实际下载：`Erase Done` / `Programming Done` / `Verify OK`，
  最终烧录时间 17:03:19。
- 烧录的 AXF SHA-256：
  `1A2B97A6A54FA15A447E150411E5E18BC4BFAC7AD7C8DCBA783CCA26B8ADCCF5`。
- 烧录的 HEX SHA-256：
  `1F7ED7328358DAEFECB24152B782BDB28FCE1C6A9A56884636F5B403DA89624C`。
- 该次烧录为 KEY 启动、heading hold 关闭、场地判据 mask 关闭；它早于本次 IN4/IN5 修正。烧录后没有触发 PB6，
  没有执行着地运动验收。
- 本轮无界面 Keil Watch 自动脚本未按预期退出，所以未将本轮 RAM/CCR 自动读取记为通过；
  已在退出调试会话后重新执行一次完整下载与 Verify，确保 MCU 恢复独立运行。

## 2026-08-15 完整系统联调结果

- 修正后的正式固件以 ARMCC 5.06u7 构建，Code=18148、RO-data=668、RW-data=136、
  ZI-data=3976，结果为 `0 Error(s), 0 Warning(s)`。
- GPIO14/PB11 的真实 Pi→STM32 链路在 115200 8N1 下连续完成三组 3 秒测试；每组 STM32
  均解析 150 帧且 CRC、格式、序号间隙错误为 0。动作依次为右转对准、对准后推进、禁撞目标
  向右避让。测试期间 `battle_state=WAIT_START`，四轮没有获得运动命令。
- 临时调试固件只用于 CMSIS-DAP 读取 RAM；完成后已于 01:46:19 恢复正式固件并出现
  `Programming Done / Verify OK`。正式 AXF/HEX SHA-256 分别为
  `BFF004CC23D7BA28B4DC22EFA069C29E022AC80FC07287AA09FF4142EC5AF766` 和
  `966F90DFC97C2A84DCC3A8C9B0D7219F88A50E9394DE0BD42E1786CD5F9FF373`。
- Pi 5 已用 `start_all_desktop.sh` 恢复正式程序：9 个业务节点与 RViz2 均在运行，N10 `/scan`
  约 9.99 Hz，相机约 19.73 Hz，AprilTag 窗口和 RViz2 均已启动，Linux 串口桥真实打开
  `/dev/ttyAMA0`。
- 当前 `/lidar/platform_state` 为 `UNKNOWN`，所以正式融合输出安全的 `TARGET_NONE`；这是未确认
  车辆在台面上时的设计门控。上台状态识别与实车运动仍须按下节在架空/受控条件下完成场测。

## 停止树莓派节点

```bash
docker rm -f computer-sensor-rviz computer-sensor-fusion
```

## 第一次场测

严格按 `docs/BATTLE_FSM_FIELD_TEST.md` 的 J 节执行：电机架空→基本方向→地面低速直行→
非接触启动→静态复核 `0x18/0x08/0x10`→倒车冲上 6 cm 台面→停车后左转约 180°→复核左右边缘→巡台→重新登台。
