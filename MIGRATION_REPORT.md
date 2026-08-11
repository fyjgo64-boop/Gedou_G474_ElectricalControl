# STM32G474 迁移报告

## 本次完成

- 在当前目录创建 STM32G474CEU6 / UFQFPN48 HAL 工程，不复用任何 F407 HAL、CMSIS、startup 或 system 文件。
- 使用 STM32CubeMX 6.18.1 和 STM32CubeG4 V1.6.3 生成 MDK-ARM 工程。
- 按 CubeMX “每个外设生成独立 `.c/.h`”模式生成 `gpio`、`dma`、`tim`、`usart` 文件。
- 使用 HSI16 + PLL 配置芯片最高 170 MHz 系统时钟；HSE 引脚保留但不使用未知晶振频率。
- 配置 TIM2 CH1~CH4 产生 50 Hz 电调/舵机脉冲，并加入上电中位、2 s 安全保持、命令超时回中位和运行时时钟校验。
- 配置 8 路低有效数字输入，并加入 1 ms 扫描、5 ms 软件去抖和集中 IN1~IN8 映射。
- 配置 USART3 视觉通信和 UART4 HWT101 通信的 DMA + Receive-to-IDLE 非阻塞接收框架。
- 实现兼容旧 7 字节 `0xBB/0x01`、`0xBB/0x02` 视觉协议的长度、帧头和方向范围检查。
- HWT101 仅保留原始数据接收和 `ImuState_t` 接口，未猜测其数据帧协议。
- 初始化 Git，并通过 ARM GCC 完成一次全量编译验证。

## 修改文件

- `Gedou_G474.ioc`：MCU、引脚、时钟、TIM2、GPIO、DMA、USART3、UART4 和代码生成配置。
- `Core/Inc`、`Core/Src`：CubeMX 生成的独立外设初始化和中断代码；`main.c` 仅在 USER CODE 区接入 App。
- `Drivers/`：STM32CubeG4 V1.6.3 所需 HAL/CMSIS 文件。
- `App/Inc`、`App/Src`：独立业务驱动和协议模块。
- `MDK-ARM/Gedou_G474.uvprojx`：加入 `App/Inc` 和 App 源文件组。
- `platformio.ini`：可重复的 GCC 编译验证配置。

## CubeMX / .ioc 配置

- MCU：STM32G474CEU6，UFQFPN48。
- 调试：PA13=SWDIO，PA14=SWCLK。
- 系统时钟：HSI=16 MHz，PLL M=4、N=85、R=2，SYSCLK/HCLK/PCLK1/PCLK2=170 MHz，Flash Latency=4，Voltage Scale 1 Boost。
- HSE：PF0/PF1 配置为外部晶振引脚并锁定，但 `PLLSource=HSI`。
- TIM2 输入时钟：170 MHz；PSC=169，计数频率=1 MHz；ARR=19999；CH1~CH4 初始 CCR=1500。
- USART3：PB10 TX、PB11 RX、115200 8N1；RX=DMA1 Channel 1。
- UART4：PC10 TX、PC11 RX、暂定 115200 8N1；RX=DMA1 Channel 2。
- GPIO：IN1~IN8 与 KEY1/KEY2 均为输入上拉；未使用且可配置的 GPIO 设为 Analog/No Pull。

## 编译结果

- 工具链：GNU Arm Embedded 7.2.1（PlatformIO 隔离验证环境）。
- 结果：0 error，链接成功并生成 ELF/BIN。
- Flash：PlatformIO 分区统计 13952 bytes（2.7%）；`arm-none-eabi-size` 的 text+data 为 14440 bytes。
- RAM：1092 / 131072 bytes（0.8%）。
- 说明：GCC 验证环境的 PlatformIO HAL 包为 V1.6.1；实际 MDK 工程内随附并使用 CubeMX 生成的 V1.6.3 HAL。当前所用 API 在两版本间兼容。

## 已验证事实

- CubeMX 生成的 `SystemClock_Config()` 明确使用 HSI PLL，并设置 170 MHz 和 `FLASH_LATENCY_4`。
- `Motor_InitSafe()` 在 PWM 启动前先写四路 1500 us，并检查 TIM2 实际时钟、1 MHz tick 和 20 ms 周期。
- PA0~PA3 的 TIM2 复用、PB10/PB11 的 USART3 复用、PC10/PC11 的 UART4 复用均由 CubeMX 生成。
- SWD 引脚未被复用。
- 代码和链接已验证；尚未连接实物下载、示波器或传感器测试。

## 仍待用户确认

- HSE 晶振实际频率；确认前继续使用内部 HSI 作为 170 MHz PLL 源。
- HWT101TTL 的实际波特率和官方帧格式。当前 115200 只是明确标注的编译占位值，`ImuState_t.valid` 保持 false。
- IN1~IN8 到 FRONT_LEFT、FRONT_RIGHT、SIDE_LEFT、SIDE_RIGHT、REAR_A、REAR_B、EDGE_LEFT、EDGE_RIGHT 的机械位置映射。
- KEY1 / KEY2 中哪个是正式启动键；当前 App 未擅自绑定启动动作。
- STAB-LS61BGS 黑线 NO 输出对 3.3 V GPIO 的电气安全和实际低有效逻辑。
- 四个电机的实车极性与旧方向矩阵是否一致。

## 下一步台架测试

1. 不接电机动力，仅给 MCU 上电，确认 SWD 可连接且 SYSCLK 为 170 MHz。
2. 接示波器检查 PA0~PA3：频率约 50 Hz，脉宽均约 1500 us；上电至少 2 s 保持中位。
3. 使用受限电源逐路测试 1000 / 1500 / 2000 us，确认电调方向和安全停机行为。
4. 逐路短接/释放 IN1~IN8，观察 `Sensor_GetSnapshot()` 的 raw/stable mask，确认低有效和去抖。
5. 向 USART3 发送 7 字节测试帧，观察 `VisionProtocol_GetState()` 和计数器。
6. 提供 HWT101 手册、当前配置和一段原始串口抓包后，再实现 yaw 解析与闭环。

## 当前阶段边界

本次完成安全底层和 Phase 0~4 的接口框架；未实现 CLIMB/SEARCH/TRACK/ATTACK 等整车状态机，也未在协议未知时实现 HWT101 yaw 闭环。这样可以先完成时钟、PWM、GPIO 和串口的台架验收，再继续迁移行为逻辑。
