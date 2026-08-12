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
