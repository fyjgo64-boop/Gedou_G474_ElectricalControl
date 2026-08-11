# Gedou G474 HAL 工程

目标器件：`STM32G474CEU6`（UFQFPN48）。工程由 STM32CubeMX 6.18.1 使用 STM32CubeG4 V1.6.3 生成，并保留 MDK-ARM 工程。

## 当前硬件配置

- SYSCLK/HCLK/PCLK1/PCLK2：170 MHz，实机 HSE 8 MHz 经 PLL（M=2、N=85、R=2），Voltage Scale 1 Boost。
- HSE：PF0/PF1 外部 8 MHz 晶振；频率已通过 CMSIS-DAP 下的 SysTick 与 UART 分频实测交叉验证。
- TIM2：PA0~PA3 对应 CH1~CH4，1 MHz 计数，20 ms 周期，四路初始 1500 us。
- 数字输入：PA5、PA6、PB0、PB2、PB12~PB15，内部上拉、低电平有效。
- USART3：PB10/PB11，115200 8N1，DMA1 Channel 1 RX + IDLE。
- UART4：PC10/PC11，115200 8N1，DMA1 Channel 2 RX + IDLE；实机已确认 HWT101 使用 115200，并按官方 11 字节 TTL 协议解析 Yaw 与校准 Z 轴角速度。
- SWD：PA13/PA14 保留。

## 目录

```text
Core/        CubeMX 生成的启动与独立外设初始化代码
Drivers/     STM32CubeG4 V1.6.3 HAL/CMSIS
App/         电机、传感器、视觉协议、HWT101 接收与解析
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
