# Gedou G474 HAL 工程

目标器件：`STM32G474CEU6`（UFQFPN48）。工程由 STM32CubeMX 6.18.1 使用 STM32CubeG4 V1.6.3 生成，并保留 MDK-ARM 工程。

## 当前硬件配置

- SYSCLK/HCLK/PCLK1/PCLK2：170 MHz，实机 HSE 8 MHz 经 PLL（M=2、N=85、R=2），Voltage Scale 1 Boost。
- HSE：PF0/PF1 外部 8 MHz 晶振；频率已通过 CMSIS-DAP 下的 SysTick 与 UART 分频实测交叉验证。
- TIM2：PA0~PA3 对应 CH1~CH4，1 MHz 计数，20 ms 周期，四路初始 1500 us。
- 数字输入：PA5、PA6、PB0、PB1、PB12~PB15，内部上拉、低电平有效。
- USART3：PB10/PB11，115200 8N1，DMA1 Channel 1 RX + IDLE。
- UART4：PC10/PC11，115200 8N1，DMA1 Channel 2 RX + IDLE；实机已确认 HWT101 使用 115200，并按官方 11 字节 TTL 协议解析 Yaw 与校准 Z 轴角速度。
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

## 单电机台架测试

`motor_bench` 提供安全的电机确认入口。实测顺序为 M1=右前、M2=右后、M3=左前、M4=左后；M2 极性与其余三路相反。向 `g_motor_bench_request` 写入 `1~4` 可请求对应车轮短时物理前进，写入 5 可请求四轮同时物理前进。

将 `g_motor_bench_loop_enabled` 置 1 后，四轮同时慢速向前运行 2 s，随后停止 3 s，每 5 s 开始下一轮。对应脉宽为 M1/M3/M4=`1600 us`、M2=`1400 us`。置 0 后不再调度新动作。

## 目录

```text
Core/        CubeMX 生成的启动与独立外设初始化代码
Drivers/     STM32CubeG4 V1.6.3 HAL/CMSIS
App/         电机、传感器空间解析、视觉协议、HWT101 接收与解析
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
