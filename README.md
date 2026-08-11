# Gedou G474 HAL 工程

目标器件：`STM32G474CEU6`（UFQFPN48）。工程由 STM32CubeMX 6.18.1 使用 STM32CubeG4 V1.6.3 生成，并保留 MDK-ARM 工程。

## 当前硬件配置

- SYSCLK/HCLK/PCLK1/PCLK2：170 MHz，HSI16 经 PLL（M=4、N=85、R=2），Voltage Scale 1 Boost。
- HSE：PF0/PF1 已保留为晶振引脚，但因晶振频率未确认，当前不参与系统时钟。
- TIM2：PA0~PA3 对应 CH1~CH4，1 MHz 计数，20 ms 周期，四路初始 1500 us。
- 数字输入：PA5、PA6、PB0、PB2、PB12~PB15，内部上拉、低电平有效。
- USART3：PB10/PB11，115200 8N1，DMA1 Channel 1 RX + IDLE。
- UART4：PC10/PC11，暂用 115200 8N1，DMA1 Channel 2 RX + IDLE；协议解析等待 HWT101 手册。
- SWD：PA13/PA14 保留。

## 目录

```text
Core/        CubeMX 生成的启动与独立外设初始化代码
Drivers/     STM32CubeG4 V1.6.3 HAL/CMSIS
App/         电机、传感器、视觉协议、HWT101 接收框架
MDK-ARM/     Keil MDK-ARM 工程
Gedou_G474.ioc
```

## 构建

Keil：打开 `MDK-ARM/Gedou_G474.uvprojx`，选择 ARM Compiler 6 后 Build。

可选的 GCC 验证：安装 PlatformIO Core 后在工程根目录执行：

```powershell
pio run -e stm32g474ceu6
```

重新使用 CubeMX 生成时，应保留 `USER CODE` 区；`App/` 文件不会被 CubeMX 覆盖。若 CubeMX 重写 Keil 工程，需要确认 `App/Inc` include path 和 `Application/User/App` 文件组仍在。

更完整的验证和待确认事项见 `MIGRATION_REPORT.md`。
