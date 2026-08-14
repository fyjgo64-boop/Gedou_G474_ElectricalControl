# Gedou G474 HAL 工程

目标器件：`STM32G474CEU6`（UFQFPN48）。工程由 STM32CubeMX 6.18.1 使用 STM32CubeG4 V1.6.3 生成，并保留 MDK-ARM 工程。

## 当前硬件配置

- SYSCLK/HCLK/PCLK1/PCLK2：170 MHz，实机 HSE 8 MHz 经 PLL（M=2、N=85、R=2），Voltage Scale 1 Boost。
- HSE：PF0/PF1 外部 8 MHz 晶振；频率已通过 CMSIS-DAP 下的 SysTick 与 UART 分频实测交叉验证。
- TIM2：PA0~PA3 对应 CH1~CH4，1 MHz 计数，20 ms 周期，四路初始 1500 us。
- 数字输入：PA5、PA6、PB0、PB1、PB12~PB15，内部上拉、低电平有效。
- USART3：PB10/PB11，115200 8N1，DMA1 Channel 1 RX + IDLE。
- USART3 现用于 Raspberry Pi 5 通信：Pi GPIO14 TX→PB11 RX、Pi GPIO15 RX←PB10 TX，并共地；
  正式比赛链路使用单向 12 字节 `TARGET_INFO` 帧，原视觉 7 字节解析仅保留兼容。详见
  [`docs/STM32_PI_UART_CHANGELOG.md`](docs/STM32_PI_UART_CHANGELOG.md)。
- UART4：PC10/PC11，115200 8N1，DMA1 Channel 2 RX + IDLE；实机已确认 HWT101 使用 115200，并按官方 11 字节 TTL 协议解析 Roll/Pitch/Yaw 与三轴角速度。
- SWD：PA13/PA14 保留。

## 光电管空间映射

2026-08-11 单路遮挡实测确认：

| 掩码 | 通道 | 物理位置 |
|---:|---|---|
| `0x01` | IN1 | 后右 |
| `0x02` | IN2 | 右侧 |
| `0x04` | IN3 | 前右直 |
| `0x08` | IN4 | 前右 45°贴地 |
| `0x10` | IN5 | 前左 45°贴地 |
| `0x20` | IN6 | 前左直 |
| `0x40` | IN7 | 后左 |
| `0x80` | IN8 | 左侧 |

`sensor_layout` 将稳定掩码继续拆分为前、左、右、后区域掩码。IN4/IN5 为底盘贴地传感器：
位为 1 表示检测到地面，位为 0 表示对应一侧腾空。它们用于登台完成和巡台边缘退避；其余
光电管仍只提供感知结果。

组合遮挡实测：前方两直管=`0x24`，前方两只贴地管=`0x18`，后方两只=`0x41`。代码分别解析为 `FRONT_STRAIGHT_PAIR`、`FRONT_45_PAIR` 和 `REAR_PAIR`。

## 比赛控制与 Keil 观察

`battle_manager` 是当前唯一比赛运动业务层，默认使用 PB6 按下后松开启动。实车启动时车尾朝向
高 6 cm、无坡面的长方体擂台边沿：按当前 G474 实车标定的朝台方向倒车冲上台面，减速稳定后在台面左转约
180°，再进入巡台、Pi 目标对准/推进和危险退避状态机。`debug_demo` 仍保留输入观察，但其旧前进电机例程默认编译关闭，
避免与比赛状态机同时抢占电机。

登台方向由 `CLIMB_PLATFORM_USE_GO` 独立配置。当前值为 `1U`，即 `MOTION_GO` 在本车登台场景中
对应实际朝台沿、车尾先上台；失败退离自动使用相反的 `MOTION_BACK`。F4 的 `go/back` 名称不再
直接套用到通道和电机装配不同的 G474，同时不改动巡台、推目标和边缘退避使用的全局动作矩阵。

Keil Watch 已加入全局 `g_battle_debug`，展开后可查看当前状态/阶段、启动条件计时、稳定传感器掩码、
IN4/IN5 贴地状态、登台边沿是否已解锁、登台次数、HWT101、直行纠偏、当前运动指令和 Pi 目标状态。详细调参和首次场测步骤见
[`docs/BATTLE_FSM_FIELD_TEST.md`](docs/BATTLE_FSM_FIELD_TEST.md)。

`g_debug_demo_state` 仍可用于查看：

- `raw_mask`、`stable_mask` 和 `detected[0..7]`，其中数组下标 0~7 分别对应 IN1~IN8；
- `imu.roll_deg/pitch_deg/yaw_deg`、三轴角速度、有效标志和更新时间；
- HWT101 有效帧、校验错误、DMA 环形缓冲溢出计数；
- PB6 KEY 的原始/去抖状态和按下计数（不再拥有电机控制权）。

PB6 KEY 使用内部上拉，插座另一端接 GND：松开为高、按下为低。进入 `WAIT_START` 后的一次稳定
“按下—松开”会启动比赛 FSM；若按键在进入 `WAIT_START` 时仍被按住，随后的稳定松开也会触发。

## 目录

```text
Core/        CubeMX 生成的启动与独立外设初始化代码
Drivers/     STM32CubeG4 V1.6.3 HAL/CMSIS
App/         已验证底层驱动、比赛 FSM、集中传感器判据、可选直行纠偏与 Pi 目标观察
docs/        从 2026-08-13 起的 Pi 5 ↔ STM32 USART3 变更与验收记录
MDK-ARM/     Keil MDK-ARM 工程
Gedou_G474.ioc
```

## 构建

Keil：打开 `MDK-ARM/Gedou_G474.uvprojx` 后 Build。当前默认配置以及“遮挡启动 + 航向保持开启”备用配置均已用
本机 MDK 5.40 / ARM Compiler 5.06 update 7 完整编译：`0 Error(s), 0 Warning(s)`。

可选的 GCC 验证：安装 PlatformIO Core 后在工程根目录执行：

```powershell
pio run -e stm32g474ceu6
```

重新使用 CubeMX 生成时，应保留 `USER CODE` 区；`App/` 文件不会被 CubeMX 覆盖。若 CubeMX 重写 Keil 工程，需要确认 `App/Inc` include path 和 `Application/User/App` 文件组仍在。

更完整的验证和待确认事项见 `MIGRATION_REPORT.md`。
