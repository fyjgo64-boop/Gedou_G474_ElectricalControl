# STM32G474 迁移报告

## 本次完成

- 在当前目录创建 STM32G474CEU6 / UFQFPN48 HAL 工程，不复用任何 F407 HAL、CMSIS、startup 或 system 文件。
- 使用 STM32CubeMX 6.18.1 和 STM32CubeG4 V1.6.3 生成 MDK-ARM 工程。
- 按 CubeMX “每个外设生成独立 `.c/.h`”模式生成 `gpio`、`dma`、`tim`、`usart` 文件。
- 通过 CMSIS-DAP 实测确认板载 HSE=8 MHz，经 PLL M=2、N=85、R=2 配置芯片最高 170 MHz 系统时钟。
- 配置 TIM2 CH1~CH4 产生 50 Hz 电调/舵机脉冲，并加入上电中位、2 s 安全保持、命令超时回中位和运行时时钟校验。
- 配置 8 路低有效数字输入，并加入 1 ms 扫描、5 ms 软件去抖和集中 IN1~IN8 映射。
- 根据逐路遮挡测试固化 8 路物理方位，并新增 `sensor_layout.c/.h` 输出前/左/右/后组合掩码、检测数量和单路物理位置。
- 新增 `debug_demo.c/.h` 统一 Keil Watch 入口，只保留 8 路光电管、HWT101 全姿态和一次性整车前进例程；删除逐轮与自动循环电机测试。
- PB6 KEY 确认为对地瞬时开关，沿用 CubeMX 输入上拉配置；增加 20 ms 去抖和“稳定按下后稳定松开”单次启动逻辑，上电安全等待期间的启动请求不会丢失。
- 电机顺序实测为 M1=右前、M2=右后、M3=左前、M4=左后；右后不再单独反相。按左右镜像安装将整车前进矩阵修正为 `+,+,-,-`。
- 配置 USART3 视觉通信和 UART4 HWT101 通信的 DMA + Receive-to-IDLE 非阻塞接收框架。
- 实现兼容旧 7 字节 `0xBB/0x01`、`0xBB/0x02` 视觉协议的长度、帧头和方向范围检查。
- 按 HWT101 官方 TTL 协议实现 11 字节帧同步、校验和、异常重同步、Roll/Pitch/Yaw、三轴角速度换算、500 ms 数据超时及诊断计数。
- 初始化 Git，并通过 ARM GCC 及 Keil MDK 5.40 / ARM Compiler 5.06 完成全量编译验证。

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
- 系统时钟：HSE=8 MHz，PLL M=2、N=85、R=2，SYSCLK/HCLK/PCLK1/PCLK2=170 MHz，Flash Latency=4，Voltage Scale 1 Boost。
- HSE：PF0/PF1 配置为外部晶振，`PLLSource=HSE`；若晶振不起振，初始化进入 `Error_Handler()`，不会启动电机 PWM。
- TIM2 输入时钟：170 MHz；PSC=169，计数频率=1 MHz；ARR=19999；CH1~CH4 初始 CCR=1500。
- USART3：PB10 TX、PB11 RX、115200 8N1；RX=DMA1 Channel 1。
- UART4：PC10 TX、PC11 RX、115200 8N1；RX=DMA1 Channel 2，Receive-to-IDLE；实机已确认 HWT101 使用 115200。
- GPIO：IN1~IN8 与 KEY1/KEY2 均为输入上拉；实机结合原理截图确认 IN4 为 PB1（非 PB2），未使用且可配置的 GPIO 设为 Analog/No Pull。

## 编译结果

- 工具链：GNU Arm Embedded 7.2.1（PlatformIO 隔离验证环境）。
- 结果：0 error，链接成功并生成 ELF/BIN。
- Flash：PlatformIO 分区统计 16972 bytes（3.2%）。
- RAM：1244 / 131072 bytes（0.9%）。
- Keil：0 Error、0 Warning，生成 AXF/HEX；Code=15608、RO-data=668、RW-data=96、ZI-data=3776。
- 说明：GCC 验证环境的 PlatformIO HAL 包为 V1.6.1；实际 MDK 工程内随附并使用 CubeMX 生成的 V1.6.3 HAL。当前所用 API 在两版本间兼容。

## 已验证事实

- CMSIS-DAP 实测发现原 24 MHz 假设会使 SysTick 慢 3 倍；修正为 8 MHz HSE 后，`SystemClock_Config()` 使用 PLL M=2、N=85、R=2，真实运行在 170 MHz。
- `Motor_InitSafe()` 在 PWM 启动前先写四路 1500 us，并检查 TIM2 实际时钟、1 MHz tick 和 20 ms 周期。
- PA0~PA3 的 TIM2 复用、PB10/PB11 的 USART3 复用、PC10/PC11 的 UART4 复用均由 CubeMX 生成。
- SWD 引脚未被复用。
- 光电管无遮挡时 raw/stable mask 均为 `0x00`；修正 IN4 到 PB1 后，右前遮挡实测 raw/stable 均为 `0x08`，GPIOB IDR 同时显示 PB1=0、PB2=1，确认右前对应 IN4/bit3。
- 单路遮挡物理映射已全部确认：IN1/`0x01`=后右、IN2/`0x02`=右侧、IN3/`0x04`=前右直、IN4/`0x08`=前右45°、IN5/`0x10`=前左45°、IN6/`0x20`=前左直、IN7/`0x40`=后左、IN8/`0x80`=左侧。
- 下载新空间解析固件后，实机当前 `stable_mask=0x40` 被正确解析为 `rear_mask=0x40`、`left_mask=0x40`、检测数量 1、单路位置 `REAR_LEFT`。
- 组合遮挡实测确认：前方两直管=`0x24`、前方两只水平俯角45°=`0x18`、后方两只=`0x41`；`sensor_layout` 已增加对应的精确组合模式枚举。
- 烧录组合模式固件后，当前后方两只遮挡被实机解析为 `stable=0x41`、`rear=0x41`、左右分量 `0x40/0x01`、数量 2、精确模式 `REAR_PAIR`。
- 单路顺序测试确认 M1=右前、M2=右后、M3=左前、M4=左后；根据左右镜像安装关系，右后不单独反相，整车 GO/BACK/RIGHT/LEFT 矩阵分别为 `++--/--++/----/++++`。
- CMSIS-DAP 触发一次前进例程后，运行段实测 CCR=`1550/1550/1450/1450 us`，2 s 后四路自动恢复 `1500 us`；运行计数 1、拒绝计数 0。
- PB6 实物按键验收通过：按下时 GPIOB IDR bit6=0，松开后 bit6=1；累计 5 次完整按下—松开均触发前进，`key_press_count=5`、`key_start_count=5`、`forward_run_count=5`、拒绝计数 0。运行段 CCR=`1550/1550/1450/1450 us`，2 s 超时后 `forward_active=0` 且四路均回到 `1500 us`。
- 因 speed=10 的 ±50 us 偏移处于电调起转死区，将 PB6 前进例程提高到 speed=20；运行段 CCR 改为 `1600/1600/1400/1400 us`，2 s 自动停止逻辑不变。
- PB6 前进例程增加固定点五次平滑 S 曲线：前 500 ms 从 1500 us 平滑加速到目标，保持 1000 ms，后 500 ms 平滑减速回 1500 us；总时长、目标速度、按键和传感器逻辑不变。
- CMSIS-DAP 分段采样确认 S 曲线生效：起点四路 1500 us；加速段依次采得 `1508/1508/1492/1492`、`1560/1560/1440/1440`；匀速为 `1600/1600/1400/1400`；减速段采得 `1583/1583/1417/1417`、`1528/1528/1472/1472`；结束后四路回到 1500 us，阶段按 RAMP_UP/CRUISE/RAMP_DOWN/IDLE 正确切换。
- 为降低实际车速，将 S 曲线目标由 speed=20 下调为 speed=15，峰值 CCR 改为 `1575/1575/1425/1425 us`，曲线时序保持不变。
- 最新统一调试快照读取到 raw/stable=`0x41`，逐路值仅 IN1 与 IN7 为 1，正确对应后右/后左双管遮挡；其余 IN2~IN6、IN8 为 0。
- HWT101 连续快照中有效帧在 1 s 内由 261 增至 361，角度/角速度时间戳同步增加，Yaw 从 159.197° 更新到 159.214°，校验错误和 DMA 溢出均为 0；静止时三轴角速度为 0。
- 已通过 Horco CMSIS-DAP v2 实机下载并校验；最终固定 115200 的 5 秒测试中 SysTick 为 5114 ms，HWT101 收到 512 个有效帧、0 溢出、0 个校验错误，Yaw 与角速度状态有效。
- CMSIS-DAP 在线方向测试：向右转时 Yaw 从 179.54° 降至 145.84°（约 -33.70°）；向左转时从 145.84° 增加并跨过 +180°，最终为 -131.37°（展开后约 +82.79°）。因此当前安装方向为右转负、左转正，闭环角差必须按 ±180° 最短路径处理。
- 方向测试期间累计 24994 个有效帧，平均 100.02 Hz，溢出和校验错误均为 0。

## 仍待用户确认

- HWT101 输出帧类型/输出频率仍可按最终控制需求在维特上位机中确认；当前已收到协议有效帧并解析到 Yaw。
- KEY2/PB7 的用途仍待确认；KEY1/PB6 已作为前进例程启动键。
- STAB-LS61BGS 黑线 NO 输出对 3.3 V GPIO 的电气安全和实际低有效逻辑。
- 继续实车确认 BACK/LEFT/RIGHT 三个运动方向；GO 前进例程的软件输出与自动停止已经验证。

## 下一步台架测试

1. 不接电机动力，仅给 MCU 上电，确认 SWD 可连接且 SYSCLK 为 170 MHz。
2. 接示波器检查 PA0~PA3：频率约 50 Hz，脉宽均约 1500 us；上电至少 2 s 保持中位。
3. 使用受限电源逐路测试 1000 / 1500 / 2000 us，确认电调方向和安全停机行为。
4. 在 Keil Watch 展开 `g_debug_demo_state`，进行双路/多路组合遮挡，观察 `stable_mask`、`detected[0..7]` 和 `g_sensor_layout_state` 的区域结果。
5. 向 USART3 发送 7 字节测试帧，观察 `VisionProtocol_GetState()` 和计数器。
6. HWT101 TX 接 PC11/UART4_RX、RX 接 PC10/UART4_TX、GND 共地；展开 `g_debug_demo_state.imu`，旋转传感器核对三轴角度、角速度和 Yaw 正负方向。

## 当前阶段边界

本次完成安全底层和 Phase 0~4 的接口框架，并完成 HWT101 数据接收解析；尚未实现 CLIMB/SEARCH/TRACK/ATTACK 等整车状态机及基于 Yaw 的运动闭环。应先完成时钟、PWM、GPIO、视觉串口和陀螺仪的台架验收，再继续迁移行为逻辑。
