# STM32G474 与 Raspberry Pi 5 启动和验收说明

## 接线

- Raspberry Pi 5 GPIO14（pin 8，TXD0）→ STM32 PB11（USART3_RX）。
- Raspberry Pi 5 GPIO15（pin 10，RXD0）← STM32 PB10（USART3_TX，当前比赛协议不使用回传）。
- 两板 GND 必须共地；UART 均为 3.3 V，禁止接入 5 V。
- HWT101 TX → STM32 PC11（UART4_RX），HWT101 RX ← PC10（UART4_TX），115200 8N1。
- 四路电机 PWM 为 TIM2 CH1..CH4：PA0、PA1、PA2、PA3。

## STM32 启动

1. 使用 CMSIS-DAP 连接 STM32，打开 `MDK-ARM/Gedou_G474.uvprojx`。
2. 编译并下载；本次验收使用 ARMCC 5.06u7，结果为 `0 Error(s), 0 Warning(s)`、`Verify OK`。
3. 上电后四路 PWM 先保持 1500 µs 中位 2 秒；无动作请求时持续中位。
4. 测试前进时，确保车轮离地或场地安全，再按下并松开 PB6；也可在 Keil Watch 将
   `g_forward_demo_request` 写为 `1`。动作是 2 秒 S 曲线前进，默认不上电自启动。
5. Keil Watch 推荐观察：`g_debug_demo_state`、`g_hwt101_state`、
   `g_hwt101_valid_frame_count`、`g_sensor_snapshot`。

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

当前模拟节点发布对手、-32°、780 mm、置信度 94；以后摄像头/雷达融合节点接管
`/perception/target_info`，串口编码和 STM32 接收不变。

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

## 停止树莓派节点

```bash
docker stop computer-sensor-stm32-link
```
