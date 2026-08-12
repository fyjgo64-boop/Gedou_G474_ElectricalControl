# Gedou G474 HAL 工程

目标器件：`STM32G474CEU6`（UFQFPN48）。工程由 STM32CubeMX 6.18.1 使用 STM32CubeG4 V1.6.3 生成，并保留 MDK-ARM 工程。

## 当前硬件配置

- SYSCLK/HCLK/PCLK1/PCLK2：170 MHz，实机 HSE 8 MHz 经 PLL（M=2、N=85、R=2），Voltage Scale 1 Boost。
- HSE：PF0/PF1 外部 8 MHz 晶振；频率已通过 CMSIS-DAP 下的 SysTick 与 UART 分频实测交叉验证。
- TIM2：PA0~PA3 对应 CH1~CH4，1 MHz 计数，20 ms 周期，四路初始 1500 us。
- 数字输入：PA5、PA6、PB0、PB1、PB12~PB15，内部上拉、低电平有效。
- USART3：PB10/PB11，115200 8N1，DMA1 Channel 1 RX + IDLE。
- USART3 现用于 Raspberry Pi 5 通信：Pi GPIO14 TX→PB11 RX、Pi GPIO15 RX←PB10 TX，并共地；
  原视觉 7 字节帧保持兼容，同时增加 CRC 心跳链路。详见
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
| `0x08` | IN4 | 前右 45° |
| `0x10` | IN5 | 前左 45° |
| `0x20` | IN6 | 前左直 |
| `0x40` | IN7 | 后左 |
| `0x80` | IN8 | 左侧 |

`sensor_layout` 将稳定掩码继续拆分为前、左、右、后区域掩码；当前只提供感知结果，不直接触发电机动作。

组合遮挡实测：前方两直管=`0x24`，前方两只水平俯角45°=`0x18`，后方两只=`0x41`。代码分别解析为 `FRONT_STRAIGHT_PAIR`、`FRONT_45_PAIR` 和 `REAR_PAIR`。

## Keil 实时调试例程

`debug_demo.c/.h` 只保留三类调试内容：8 路光电管、HWT101 姿态和整车前进。Keil Watch 中展开 `g_debug_demo_state` 即可同时查看：

- `raw_mask`、`stable_mask` 和 `detected[0..7]`，其中数组下标 0~7 分别对应 IN1~IN8；
- `imu.roll_deg/pitch_deg/yaw_deg`、三轴角速度、有效标志和更新时间；
- HWT101 有效帧、校验错误、DMA 环形缓冲溢出计数；
- PB6 KEY 的原始/去抖状态、按下次数、启动次数，以及前进例程运行状态。

也可以在 Keil Watch 中将 `g_forward_demo_request` 写为 `1`，触发与 PB6 完全相同的一次前进
例程；请求被消费后变量自动清零。

PB6 KEY 使用内部上拉，插座另一端接 GND：松开为高、按下为低。按键稳定按下 20 ms，再稳定松开 20 ms 后触发一次前进；长按不会重复触发。如果按下—松开发生在上电 2 s 电机安全等待期间，启动请求会保留到电机就绪。

电机顺序为 M1=右前、M2=右后、M3=左前、M4=左后。左右电机因镜像安装，整车前进矩阵为 `+,+,-,-`。触发后的 2 s 动作分为 500 ms 五次平滑 S 曲线加速、1000 ms 匀速和 500 ms S 曲线减速；PWM 从四路 `1500 us` 平滑过渡到 `1575/1575/1425/1425 us`，再平滑回到 `1500 us`。上电默认不运行且不循环。

## 目录

```text
Core/        CubeMX 生成的启动与独立外设初始化代码
Drivers/     STM32CubeG4 V1.6.3 HAL/CMSIS
App/         电机、传感器空间解析、视觉协议、HWT101 接收与解析
docs/        从 2026-08-13 起的 Pi 5 ↔ STM32 USART3 变更与验收记录
MDK-ARM/     Keil MDK-ARM 工程
Gedou_G474.ioc
```

## 构建

Keil：打开 `MDK-ARM/Gedou_G474.uvprojx` 后 Build。当前工程已用本机 MDK 5.40 / ARM Compiler 5.06 完整编译通过。

可选的 GCC 验证：安装 PlatformIO Core 后在工程根目录执行：

```powershell
pio run -e stm32g474ceu6
```

重新使用 CubeMX 生成时，应保留 `USER CODE` 区；`App/` 文件不会被 CubeMX 覆盖。若 CubeMX 重写 Keil 工程，需要确认 `App/Inc` include path 和 `Application/User/App` 文件组仍在。

更完整的验证和待确认事项见 `MIGRATION_REPORT.md`。
