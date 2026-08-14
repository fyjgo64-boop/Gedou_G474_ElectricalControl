# Raspberry Pi 5 ↔ STM32G474 USART3 变更记录

本文件记录自 2026-08-13 开始的串口通信变更。原有电机、光电管、HWT101、视觉 7 字节帧、
CubeMX 初始化和 Keil 工程配置保持不变。

## 硬件与串口

- Raspberry Pi 5：RP1 UART0，`GPIO14/pin 8=TXD0`、`GPIO15/pin 10=RXD0`，Linux 设备
  `/dev/ttyAMA0`。
- STM32G474CEU6：USART3，`PB10=USART3_TX(AF7)`、`PB11=USART3_RX(AF7)`，现有配置
  115200 8N1、RX DMA1 Channel 1 + IDLE 中断。
- 交叉接线：Pi GPIO14 TX → STM32 PB11 RX；Pi GPIO15 RX ← STM32 PB10 TX；两板 GND 共地。
- 两端均为 3.3 V TTL，不得接 5 V 信号。

## 新增链路协议

在现有 USART3 字节流上增加 8 字节、CRC 校验的心跳帧，不改变原有 `0xBB` 视觉协议：

| 偏移 | 字段 | PING | PONG |
|---:|---|---:|---:|
| 0 | 帧头 | `0xA5` | `0xA5` |
| 1 | 版本 | `0x01` | `0x01` |
| 2 | 类型 | `0x01` | `0x81` |
| 3–4 | 16 位序号 | 小端 | 原样返回 |
| 5 | 状态/保留 | `0x00` | `0x00` |
| 6–7 | CRC-16/CCITT-FALSE | 对 0–5 字节计算，小端 | 同左 |

CRC 参数：poly=`0x1021`、init=`0xFFFF`、refin=false、refout=false、xorout=`0x0000`。
树莓派每 500 ms 发送 PING，STM32 校验后回复 PONG；任一端 1500 ms 未收到有效对端帧即判定断链。

## STM32 文件变更

- `App/Inc/pi_link_protocol.h`：链路状态、帧长和解析接口。
- `App/Src/vision_protocol.c`：在原视觉解析器之外增加独立 `0xA5` 流式解析和 CRC 校验。
- `App/Src/vision_uart.c`：复用 USART3 RX DMA 环形缓冲，主循环内生成/发送 PONG。
- `App/Inc/vision_uart.h`：增加 TX 错误计数读取。
- `App/Inc/debug_demo.h`、`App/Src/debug_demo.c`：把链路状态加入 `g_debug_demo_state`，供
  CMSIS-DAP/Keil Watch 查看。
- `App/Inc/app_config.h`：增加链路超时配置。

## 构建、烧录与当前实测

- 使用 MDK 5.40 / ARM Compiler 5.06 update 7 隔离构建：`0 Error(s), 0 Warning(s)`；不关闭或
  覆盖用户当前打开的 Keil 会话及其未提交 `.uvprojx/.uvoptx` 修改。
- Windows 已识别 `Horco CMSIS-DAP v2`；µVision 命令行完成 `Erase Done`、`Programming Done`、
  `Verify OK`，固件已写入 STM32。
- 树莓派实测 GPIO14/15 pinmux 分别为 `TXD0/RXD0`，`/dev/ttyAMA0` 存在且 115200 8N1 ROS
  串口桥已打开；ROS `/serial/tx` 以 2 Hz 发送 PING，`/stm32/link_status` 以 5 Hz 发布。
- 当前 `pong_count=0`、`connected=false`：软件两端已运行，但实机未收到回传。后续应先断电检查
  TX/RX 是否按上述方式交叉、GND 是否共地、是否确实接到 PB10/PB11，再重新验收；不要把同名
  TX 接同名 TX。

### 2026-08-13 接线调整后复测

- 不修改代码、不重新烧录，重新启动 `computer-sensor-stm32-link` 后约 0.5 秒建立链路。
- 清零后的连续实测为 `ping_count=12`、`pong_count=12`、`crc_error_count=0`、
  `format_error_count=0`、`timeout_count=0`。
- `/stm32/link_status.connected=true`，最后序号为 12，实测往返延迟约 3.15 ms。
- 结论：Pi GPIO14/15 ↔ STM32 USART3 的 115200 8N1 双向通信已通过实机验收。

## CMSIS-DAP 调试观察

Keil Watch 中展开 `g_debug_demo_state.pi_link`：

- `connected`：STM32 最近 1500 ms 内是否收到有效 PING；
- `last_sequence`、`valid_ping_count`：Pi→STM32 接收情况；
- `crc_error_count`、`format_error_count`：线路/协议错误；
- `reply_count`、`pi_link_uart_tx_error_count`：STM32→Pi 回复情况。

## 官方依据

- [STM32G474CE 数据表](https://www.st.com/resource/en/datasheet/stm32g474ce.pdf)：PB10/PB11 的
  AF7 分别为 USART3_TX/USART3_RX。
- [STM32G4 HAL/LL 用户手册 UM2570](https://www.st.com/resource/en/user_manual/dm00610707.pdf)：
  UART 支持 polling、interrupt 和 DMA 编程模型。
- [Raspberry Pi UART 官方文档](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html#configure-uarts)：
  Pi 5 使用 `uart0-pi5` 等 overlay；UART 为 3.3 V。
- [ARM CMSIS-DAP 官方说明](https://arm-software.github.io/CMSIS-DAP/latest/index.html)：CMSIS-DAP
  为 Cortex 调试访问提供统一 USB 接口。
- [Keil µVision 命令行](https://www.keil.com/support/man/docs/uv4/uv4_commandline.asp)：`-b` 构建、
  `-f` 下载、`-d` 调试。

## 2026-08-13：切换为单向 `TARGET_INFO` 比赛帧

按最终职责边界，树莓派只向 STM32 提供目标语义，STM32 不再回传 PONG。旧的 8 字节心跳实现已替换为
12 字节 `TARGET_INFO` 接收器；树莓派端详细字段定义见
`ComputerSensor/docs/TARGET_INFO_PROTOCOL.md`。

- 帧头/类型：`A5 5A 10`；序号为 8 位自然回绕。
- 方位角 `int16` 小端（左正右负），距离 `uint16` 小端毫米，未知距离 `0xFFFF`。
- CRC 改为覆盖字节 0..10 的 CRC-8/SMBUS（poly `0x07`、init `0x00`）。
- STM32 严格校验目标枚举、置信度、flags 保留位及有效方位范围。
- 超过 200 ms 没有合法帧时，只清除 `frame_fresh` 和 `target_valid`，不触发故障或电机动作。
- `g_debug_demo_state.pi_target` 提供字段、计数器和序号，供 CMSIS-DAP/Keil Watch 验证。
- 原 `0xBB` 视觉解析代码保留兼容，但正式树莓派比赛链路只发送 `TARGET_INFO`。

### 实机结果

- ARMCC 5.06u7：`0 Error(s), 0 Warning(s)`；CMSIS-DAP 下载完成并 `Verify OK`。
- 在首个合法帧处通过临时调试断点读取解析状态：target=1、bearing=-32、distance=780、
  confidence=94，四个 flags 均有效；合法帧计数为 1，CRC/格式/序号间隙错误均为 0。
- 验收断点仅存在于隔离构建副本，最终提交与最终烧录固件不含调试断点或调试 hook。

## 2026-08-13：恢复原前进例程入口

- 恢复 `g_forward_demo_request`：在 Keil Watch 中写入非零值可请求一次前进例程。
- PB6 按下后松开的原有启动入口继续保留；两个入口共用同一套电机就绪检查、2 秒运行时间和
  500 ms 五次 S 曲线升降速，不复制电机控制逻辑。
- Watch 请求会在处理后清零；若电机尚未完成安全启动则记录一次拒绝，不产生运动。

## 2026-08-13：整机无动作验收

完整启动和实测值见 `docs/STARTUP_AND_HARDWARE_ACCEPTANCE.md`。CMSIS-DAP 在 STM32 运行 3 秒时
确认 Pi→STM32 已接收 150 个合法目标帧、HWT101 已接收 300 个合法帧、光电 mask 为 `0x38`，
协议和传感器错误计数均为 0；四路电机 PWM 保持 1500 µs 中位，本次未触发运动。

## 2026-08-13：比赛登台/巡台 FSM

- 新增 `battle_manager`：在 App 层实现按键/六路遮挡启动、倒车登台、失败重试、转身、巡台、
  危险退避、重新登台入口与故障停车，全部使用 tick 驱动的非阻塞状态。
- 新增 `battle_sensors`：所有场地语义只使用 `stable_detected_mask` 并集中封装；未经场地实测的
  登台/边缘/掉台 mask 默认为 0，不臆测映射。
- 新增 `heading_hold`：只用于巡台直行的可选短时航向 PD 辅助，默认关闭，IMU 无效时旁路。
- 旧 `debug_demo` 电机拥有权默认关闭；保留输入观察，避免与比赛 FSM 竞态。
- `TARGET_INFO` 帧、CRC、USART3 DMA 与 Pi 超时语义均未改变；Pi 状态目前仅被观察，不控制电机。
- Keil ARMCC 5.06u7 的默认配置和 SENSOR_COVER + heading hold 开启配置均为
  `0 Error(s), 0 Warning(s)`。现场调参、风险项和首次测试顺序见 `docs/BATTLE_FSM_FIELD_TEST.md`。

## 2026-08-13：修正 IN4/IN5 登台与贴地边缘逻辑

- 对比旧 F407 `left_bian/right_bian` 逻辑并结合 G474 已确认映射：IN4=`0x08` 为前右贴地，
  IN5=`0x10` 为前左贴地；稳定 mask 位 1 表示检测到地面。
- 每次登台尝试先等待 `stable_detected_mask & 0x18 == 0x18` 解锁，再以 IN4/IN5 任一位消失
  作为从贴地到腾空的登台完成事件，避免上电悬空或断线直接误判成功。
- 巡台恢复旧工程方向语义：IN5 腾空触发左侧危险、后退后右转；IN4 腾空触发右侧危险、
  后退后左转。两侧均腾空时沿用 `BATTLE_ESCAPE_BOTH_TURN_LEFT`。
- Keil Watch 增加 `front_left_ground`、`front_right_ground`、`climb_ground_armed`。
- 旧 F407 用独立 ADC 条件判断掉台重登；该硬件在 G474 尚未映射，所以 `BATTLE_RECLIMB_*`
  保持关闭，不将 IN4/IN5 的边缘状态误当作掉台重登条件。
- 默认 Keil target 已用 ARMCC 5.06u7 全量构建：Code=17716，`0 Error(s), 0 Warning(s)`；
  另以 `0x00 -> 0x08 -> 0x18 -> 0x08`、重试复位后 `0x00 -> 0x18 -> 0x10` 及四种巡台
  组合执行主机断言测试，全部通过。本次仅修正与编译，尚未重新烧录。

## 2026-08-15：修正开局登台方向并接入 Pi 决策（登台方向结论已被后续 F4 复核推翻）

- 依据当前实车“车头朝坡台”的安装方式，将登台加速、持续运行和完成减速统一由 `MOTION_BACK`
  修正为 `MOTION_GO`；底层 M1/M2/M3/M4 的已验证前进矩阵 `{+,+,-,-}` 保持不变。
- 3 秒未完成时的重试动作相应由前进改为短暂后退；状态名改为 `CLIMB_RETRY_BACK`，避免名称与
  实际动作相反。
- 前进登台后车头已朝台内，默认关闭旧倒车方案所需的 180° 转身，稳定 100 ms 后直接进入巡台。
- 检查相邻方向逻辑：IN5（前左贴地）腾空仍为左侧危险，后退后右转；IN4（前右贴地）腾空仍为
  右侧危险，后退后左转。该部分与实测空间映射一致，未反转。
- `Battle_HandlePiTarget()` 正式接入比赛 FSM：目标在左/右时转向，进入 ±8° 且连续稳定后推进；
  `TARGET_AVOID`/`TARGET_OBSTACLE` 朝目标相反方向转开。光电边缘保护优先级最高。
- Pi 接管后若串口帧超时，STM32 停车等待；置信度不足、距离或方位无效时也不推进，避免盲撞。
- 在 `g_battle_debug` 中加入稳定标志、接管锁存、动作和置信度，便于 CMSIS-DAP 观察。
- 上述必要 STM32 控制代码均补有中文注释，解释机械方向、安全优先级和失联行为。

### 2026-08-15 实机串口与决策验收

- ARMCC 5.06 update 7 隔离全量构建：Code=18148、RO-data=668、RW-data=136、
  ZI-data=3976，`0 Error(s), 0 Warning(s)`。
- CMSIS-DAP 读取确认 USART3 已启用 RX/TX、DMA RX 和 IDLE 中断，BRR=`0x05C4`；GPIOB
  AFRH 的 PB10/PB11 均为 AF7。正式方向为 Pi GPIO14 TX → STM32 PB11 RX。
- 在 STM32 始终停留 `WAIT_START`、不会驱动电机的条件下，分别由 Pi 5 以 50 Hz 发送三组
  `TARGET_INFO`，每组运行 3 秒后均收到 150 个合法帧，CRC、格式和序号间隙错误均为 0：
  - 对手 `-32 deg / 780 mm / 94%` → `BATTLE_PI_ACTION_TURN_RIGHT=3`；
  - 对手 `0 deg / 600 mm / 90%` 且 stable → `BATTLE_PI_ACTION_PUSH=4`；
  - 禁撞目标 `+20 deg / 500 mm / 90%` → `BATTLE_PI_ACTION_AVOID_RIGHT=6`。
- 验收使用的断点与 3 秒观察 hook 只存在于 `C:\codex-stm32-inspect-20260815` 临时副本，
  不在 Git 工程与正式固件中。验收后已重新下载正式 AXF，日志为
  `Erase Done / Programming Done / Verify OK`（01:46:19）。
- 正式 AXF SHA-256 为
  `BFF004CC23D7BA28B4DC22EFA069C29E022AC80FC07287AA09FF4142EC5AF766`；正式 HEX
  SHA-256 为 `966F90DFC97C2A84DCC3A8C9B0D7219F88A50E9394DE0BD42E1786CD5F9FF373`。

## 2026-08-15：STM32 自有代码中文注释完善

- 注释范围覆盖 `App/Inc`、`App/Src`，以及 `Core/Src` 中与应用相关且可由 CubeMX 保留的
  `USER CODE` 区域；没有批量修改 STM32 HAL、CMSIS、启动文件或第三方库。
- 配置文件按时钟/PWM、光电输入、Pi USART3、HWT101 UART4、启动、登台、边缘退避、Pi 目标控制
  和航向保持分组，明确每个关键参数的单位、极性及安全作用。
- 协议代码写明 12 字节 `TARGET_INFO` 的逐字节布局、小端序、CRC-8/SMBUS 覆盖范围、序号回绕、
  超时语义和旧 `0xBB` 协议兼容方式。
- 电机、光电管、IMU 和 DMA 环形缓冲代码补充初始化顺序、数据流、故障恢复、看门狗以及低有效
  输入语义；特别注明前进矩阵 `{+,+,-,-}` 与 M1..M4 机械位置。
- 比赛 FSM 在代码对应分支注明每个状态的进入/退出条件、登台方向、边缘左右映射、转弯 IMU
  与定时回退，以及 `FAULT > 重登 > 边缘 > Pi > 巡逻` 的固定安全优先级。
- 对 33 个已修改 C/H 文件执行去注释、去空白后的逐字符比较，结果全部一致，确认没有改变变量、
  宏值、控制流、协议字节或外设配置。
- 使用隔离工程和 ARMCC 5.06 update 7 完成全量 Rebuild：Code=18148、RO-data=668、
  RW-data=136、ZI-data=3976，`0 Error(s), 0 Warning(s)`；生成 HEX 的 SHA-256 仍为
  `966F90DFC97C2A84DCC3A8C9B0D7219F88A50E9394DE0BD42E1786CD5F9FF373`，与注释前正式固件
  完全一致，因此本轮无需重新烧录。

## 2026-08-15：按 F4 原工程恢复车尾朝擂台的倒车登台与台上转身（动作枚举随后按实车反馈修正）

- 用户进一步确认真实场景不是坡台：比赛平台是高 6 cm、无坡面的长方体，机器人启动时车尾
  朝向垂直台沿，需要倒车冲上平台后再在台面转 180°。
- 逐行复核 `Gedou_car2/BSP/src/chassis_control.c`：F4 `shangtai()` 以 `run(back, i)` 按
  0、4、…、56 每 50 ms 倒车加速；3 s 未完成时 `run(go, 15)` 向前 1 s 后重试；检测完成后
  继续按 `back` 方向从 60 向 20 减速，每级 40 ms，再停车稳定 100 ms。
- F4 随后调用 `turn_back()`，其实现为 `run(left, 30)` 持续 427 ms 后停车。G474 保留现有
  非阻塞 FSM，但恢复同一动作顺序：`BACK` 加速/保持/减速 → 中位 100 ms → `LEFT` 427 ms
  → 巡台；超时重试改回 `GO` 1 s。
- `CLIMB_TURN_AROUND_ENABLE=1U`；默认 `CLIMB_TURN_USE_IMU=0U`，先复现 F4 已使用的定时转身。
  后续只有在确认 HWT101 正负方向、零点和实车 180° 误差后，才切换 IMU 闭环。
- IN4/IN5 仍严格保留 F4 的沿语义：先观察两侧贴地，再等待任一侧贴地信号消失才进入减速。
  该沿是登台收尾触发条件，不自动等价于四轮已经完全落稳；首次实车必须受控观察并调参。
- 在隔离目录 `C:\codex-stm32-step-platform-build-20260815` 使用 ARMCC 5.06 update 7 全量
  Rebuild：Code=18184、RO-data=668、RW-data=136、ZI-data=3976，结果为
  `0 Error(s), 0 Warning(s)`。九项静态断言确认加速/恒速/减速均为 `BACK`、超时重试为 `GO`、
  稳定后进入 `LEFT` 定时转身，配置为 427 ms。
- 通过 CMSIS-DAP 下载并校验通过，日志为 `Erase Done / Programming Done / Verify OK`
  （02:33:10）。烧录后没有按 PB6，未让车轮运动；6 cm 实台冲台和实际 180° 误差仍必须按场测
  文档由人员守着总电源验证。
- 本次 AXF SHA-256：`564AC6B8332242A69D396BC00D99072281A7010CABCB42D53C7F014CC30F23B2`；
  HEX SHA-256：`F79E63BFA7EC856638DEA640F2F99F066E1ACC26EB8D4445F05506D013DECC8F`。

## 2026-08-15：按最新实车反馈修正 G474 登台业务方向

- 烧录后实车反馈“登台方向反了”。这证明不能把 F4 `run(back)` 的枚举名称直接等同于 G474
  的 `MOTION_BACK`：两代工程的 PWM 通道顺序和电机装配映射不同。
- 保留曾用于 G474 前进例程的全局电机矩阵，避免未经复测同时反转巡台、推目标和边缘退避；新增
  `CLIMB_PLATFORM_USE_GO` 作为登台业务的独立方向标定。
- 当前 `CLIMB_PLATFORM_USE_GO=1U`：登台加速、恒速和减速统一使用 `MOTION_GO`，其机械目标仍是
  车尾朝台沿、倒着冲上 6 cm 平台；3 s 失败退离自动使用相反的 `MOTION_BACK`。
- 重试状态改名为与枚举无关的 `BATTLE_STATE_CLIMB_RETRY_AWAY`，避免再次把“前/后”代码名称误当
  作未经实车确认的机械方向。
- 隔离 ARMCC 5.06 update 7 全量 Rebuild：Code=18184、RO-data=668、RW-data=136、
  ZI-data=3976，`0 Error(s), 0 Warning(s)`；8 项静态断言确认三个登台阶段均使用朝台宏、重试
  使用反向宏，停车后仍进入左转 427 ms。
- 第一次 CMSIS-DAP 下载因瞬时 `Target DLL has been cancelled` 未写入；确认隐藏进程已退出后重试，
  正式结果为 `Erase Done / Programming Done / Verify OK`（02:42:48）。没有按 PB6，未触发运动。
- 修正版 AXF SHA-256：`F9D99A30AA195EB1979ED4385066FE1E92C51D2475DD08BDF9C64C82D94A4624`；
  HEX SHA-256：`901666B158A4B7DA9012BAD10FF16DBE99527208D600494368D7D063B027D127`。
