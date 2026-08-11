# STM32F407 → STM32G474 底盘工程迁移说明（给 Codex / Agent）

> **用途**：本文件是新 STM32G474CEU6 HAL 工程的迁移上下文与实现约束。  
> 用户会先手动创建一个**空的 STM32G474CEU6 HAL 工程**，再让 Codex 在该工程目录中完成配置、驱动和旧逻辑迁移。  
> **优先级**：新硬件事实 > 本文件 > 旧 F407 工程。旧工程只能作为“行为与协议参考”，不能作为新工程的硬件配置来源。

---

## 0. 给 Codex 的直接执行要求

读取本文件后，先完整检查当前目录中的：

- `.ioc`
- `Core/Inc`、`Core/Src`
- `Drivers/`
- 工程文件（如 `.uvprojx` / CubeIDE 工程文件）
- 如果目录中同时放有旧工程 `Gedou_car2` 或 `Gedou_car2.zip`，只读参考，不要覆盖或改写旧工程

然后按本文的 **Phase 0 → Phase 6** 顺序执行。

### 硬规则

1. **不要把 F407 的 HAL / CMSIS / startup / system 文件复制到 G474。**
2. **不要直接把旧 `main.c / tim.c / usart.c / gpio.c / adc.c / dma.c` 覆盖到新工程。**
3. 优先通过 CubeMX `.ioc` / 当前 G4 HAL 工程完成底层配置。若环境无法安全修改或重新生成 `.ioc`，必须保留 CubeMX 生成结构，只在 `USER CODE` 区或新增业务文件中实现，并在 `MIGRATION_REPORT.md` 中列出需要用户手工在 CubeMX 完成的项目。
4. 不允许猜测未知硬件参数。所有不确定项放到本文末尾的 **“待确认项”**，并让代码通过宏/配置结构可修改。
5. 新代码必须**可编译、分层、非阻塞**。控制逻辑中禁止继续大量使用 `while(...)` 忙等和 `HAL_Delay()` 做动作时序。
6. 电机默认必须安全：**上电即中位/停止，通信丢失、异常或状态未知时回中位。**
7. 保留 SWD：`PA13 = SWDIO`，`PA14 = SWCLK`，绝对不要复用。
8. 未使用 GPIO 优先配置为 **Analog / No Pull**，降低悬空和干扰；但不要误改 HSE、SWD 和已占用引脚。
9. 不引入 FreeRTOS，除非用户后续明确要求。当前采用 HAL + super-loop + 非阻塞状态机即可。
10. 完成每个 Phase 后都要先保证编译通过，再进入下一 Phase。

---

# 1. 新硬件目标平台

## MCU

- **STM32G474CEU6**
- 封装：**UFQFPN48**
- HAL 工程
- 新工程必须使用 STM32G4 HAL / CMSIS

## 已确认的新引脚分配

| 分类 | 信号 | STM32G474 引脚 | 外设/功能 |
|---|---|---:|---|
| 电机 | MOTOR1 | PA0 | TIM2_CH1 |
| 电机 | MOTOR2 | PA1 | TIM2_CH2 |
| 电机 | MOTOR3 | PA2 | TIM2_CH3 |
| 电机 | MOTOR4 | PA3 | TIM2_CH4 |
| 数字输入 | IN1 | PA5 | GPIO Input |
| 数字输入 | IN2 | PA6 | GPIO Input |
| 数字输入 | IN3 | PB0 | GPIO Input |
| 数字输入 | IN4 | PB2 | GPIO Input |
| 数字输入 | IN5 | PB12 | GPIO Input |
| 数字输入 | IN6 | PB13 | GPIO Input |
| 数字输入 | IN7 | PB14 | GPIO Input |
| 数字输入 | IN8 | PB15 | GPIO Input |
| HWT101 | UART4_TX | PC10 | UART4_TX |
| HWT101 | UART4_RX | PC11 | UART4_RX |
| 外部通信 | USART3_TX | PB10 | USART3_TX |
| 外部通信 | USART3_RX | PB11 | USART3_RX |
| 按键 | KEY1 | PB6 | GPIO Input |
| 按键 | KEY2 | PB7 | GPIO Input |
| 调试 | SWDIO | PA13 | SYS_SWDIO |
| 调试 | SWCLK | PA14 | SYS_SWCLK |
| 外部时钟 | HSE_IN | PF0 | RCC_OSC_IN |
| 外部时钟 | HSE_OUT | PF1 | RCC_OSC_OUT |

> 注意：当前 CubeMX 截图已经按上述方式分配。**HSE 晶振实际频率尚未在本文件中确认，不得猜。**

---

# 2. 新传感器硬件

## 2.1 光电开关型号

旧工程中的模拟红外方案已经更换为：

- **STANBON / 施特安邦 STAB-LS61BGS**
- NPN 型光电开关
- 线长约 2 m（产品图）
- 四线定义由产品图确认：

| 线色 | 定义 |
|---|---|
| 棕色 | 电源正极 V+ |
| 蓝色 | 电源负极 GND |
| 黑色 | 常开输出 NO |
| 白色 | 常闭输出 NC |

新 PCB 的每路传感器接口为三线：`GND / INx / VIN`。因此计划使用：

- 棕色 → VIN
- 蓝色 → GND
- 黑色 NO → INx
- 白色 NC → 不接，单独绝缘

### GPIO 逻辑建议

若实物确认黑色 NO 为标准 **NPN 开集电极/下拉型输出**，则：

- GPIO 使用 3.3 V 上拉（当前 PCB 未见独立上拉电阻时，可先使用 MCU 内部 Pull-Up 台架验证）
- 未检测：GPIO = 1
- 检测到目标：GPIO = 0
- 软件统一定义：**active-low / 低电平有效**

实现时不要在业务层散落 `HAL_GPIO_ReadPin()` 判断。统一由 `sensor_driver` 转换成 `bool detected`。

## 2.2 新传感器空间拓扑

预计 8 路数字输入对应 8 个检测通道：

1. 前左光电 `FRONT_LEFT`
2. 前右光电 `FRONT_RIGHT`
3. 左侧光电 `SIDE_LEFT`
4. 右侧光电 `SIDE_RIGHT`
5. 后部光电 A `REAR_A`
6. 后部光电 B `REAR_B`
7. 左边缘传感器 `EDGE_LEFT`
8. 右边缘传感器 `EDGE_RIGHT`

几何关系已确认：

- **前左 / 前右两只光电的发射/检测光轴彼此平行。**
- **后部原来 1 只红外改为 2 只光电，后部两只光电的光轴彼此正交（90°）。**

### 非常重要

目前只确认了 MCU 网络名 `IN1 ~ IN8`，**还没有确认每个 INx 对应上面哪一个物理位置**。

因此 Codex 必须：

- 在 `sensor_map.h/.c` 或 `board_config.h` 中建立**集中映射表**
- 不要把 `IN1` 直接写死成 `FRONT_LEFT`，除非工程目录里已有明确接线表
- 如果没有物理映射表，先保留：

```c
SENSOR_CH_IN1 ... SENSOR_CH_IN8
```

并在 `MIGRATION_REPORT.md` 中明确要求用户之后补充物理位置映射。

---

# 3. 新电机 PWM 要求

## 3.1 新引脚

使用 TIM2 四通道：

- PA0 → TIM2_CH1 → MOTOR1
- PA1 → TIM2_CH2 → MOTOR2
- PA2 → TIM2_CH3 → MOTOR3
- PA3 → TIM2_CH4 → MOTOR4

## 3.2 PWM 的物理意义

旧工程并不是普通高频直流 PWM，而是类似电调/舵机的脉宽命令：

- 频率：**50 Hz**
- 周期：**20 ms**
- 中位/停止：**1500 us**
- 典型负方向端：**1000 us**
- 典型正方向端：**2000 us**

### 新工程必须按“微秒”建模

目标配置：

- TIM2 counter tick = **1 MHz**，即 1 count = 1 us
- ARR = `20000 - 1`
- neutral = `1500`
- full reverse = `1000`
- full forward = `2000`

**不要直接写死 Prescaler。** 先从实际 Clock Tree 得到 TIM2 输入时钟，再计算：

```text
PSC = TIM2_CLK / 1_000_000 - 1
ARR = 20_000 - 1
```

如果无法精确得到 1 MHz，需要报告原因，不要默默使用错误参数。

## 3.3 上电安全

新工程必须：

1. 初始化 TIM2；
2. 四路 CCR 先写 1500 us；
3. 再启动 PWM；
4. 上电后至少保持一段安全中位时间（旧工程为 2 s；新工程可保留该行为，但建议用非阻塞状态机计时）；
5. 任何 FAULT / 通信超时 / 未知状态 → 四路回 1500 us。

---

# 4. 旧 F407 工程：只用于行为参考

旧 MCU：

- STM32F407VET6
- LQFP100

旧工程关键结构：

```text
main
 ├─ 初始化 GPIO / DMA / ADC2 / TIM1 / USART2 / USART3 / TIM2 / TIM3
 ├─ control_init()
 ├─ qidong_key()
 ├─ shangtai()
 └─ main_control() -> 内部永久 while(1)
```

旧工程本质是：

> 中断 / DMA 后台更新 flag + 前台 `while / if / HAL_Delay` 阻塞式行为控制。

新工程**保留行为，不照抄阻塞式实现**。

---

# 5. 旧工程准确引脚和功能

## 5.1 旧电机 PWM

| 旧引脚 | 外设 | 逻辑 |
|---|---|---|
| PE9 | TIM1_CH1 | MOTOR1 |
| PE11 | TIM1_CH2 | MOTOR2 |
| PE13 | TIM1_CH3 | MOTOR3 |
| PE14 | TIM1_CH4 | MOTOR4 |

旧 TIM1：

- Timer clock = 168 MHz
- PSC = 1680 - 1
- ARR = 2000 - 1
- 1 count = 10 us
- neutral CCR = 150 → 1500 us

## 5.2 旧 ADC2 红外

旧 ADC2 DMA 共采 6 路：

| DMA index | 引脚 | ADC 通道 | 旧用途 |
|---:|---|---|---|
| [0] | PA0 | ADC2_IN0 | 左前红外 |
| [1] | PA1 | ADC2_IN1 | **采样但业务未使用** |
| [2] | PA2 | ADC2_IN2 | 右侧红外 |
| [3] | PB1 | ADC2_IN9 | 右前红外 |
| [4] | PC0 | ADC2_IN10 | 后红外 |
| [5] | PC1 | ADC2_IN11 | 左侧红外 |

旧逻辑使用 ADC 窗口阈值：

- 左前 / 右前：约 `0x0500 < ADC < 0x0BFF`
- 左 / 右：约 `0x0500 < ADC < 0x0A00`
- 后：约 `0x0800 < ADC < 0x0A00`

其中旧 `left_flag`、`right_flag` 虽然计算，但主控制基本未真正使用。

### 新工程处理

**ADC2 + DMA + TIM2 TRGO 这整条旧红外链路淘汰。**  
新 STAB 直接使用数字 GPIO 状态。

## 5.3 旧边缘输入

- PC8 → `left_bian`
- PC7 → `right_bian`
- GPIO Pull-Up
- TIM3 周期约 1 kHz 读取

新工程可以继续 1 ms 左右读取数字输入，但不必为了 GPIO 扫描专门占用旧 TIM3。可以使用 non-blocking 1 ms software tick / scheduler。

## 5.4 旧启动按键

- PD1，Pull-Up
- `qidong_key()` 等待按键动作

新工程改为 PB6/PB7 的 KEY1/KEY2，但具体哪个承担“启动键”需见“待确认项”。

---

# 6. 旧电机动作语义 —— 必须保留用于初始迁移

旧 `run(state, speed)` 中：

```c
st2 = st2 / 2;
```

因为旧 1 count = 10 us，所以 legacy `speed = 0~100` 最终对应约 `0~500 us` 偏移。

新工程为了兼容旧动作参数，可以先定义：

```text
delta_us = clamp(speed, 0, 100) * 5 us
```

例如：

- speed 20 → 100 us
- speed 30 → 150 us
- speed 65 → 325 us
- speed 100 → 500 us

### 旧方向矩阵

以下是旧代码真实方向关系，第一版迁移必须先保持一致，之后通过实车测试再校正：

| 动作 | M1 | M2 | M3 | M4 |
|---|---:|---:|---:|---:|
| STOP | 0 | 0 | 0 | 0 |
| GO | + | - | - | - |
| BACK | - | + | + | + |
| RIGHT | - | + | - | - |
| LEFT | + | - | + | + |

其中 `+/-` 表示相对于 1500 us 的正/负偏移。

建议新驱动不要写死四个 `__HAL_TIM_SET_COMPARE()` 到各业务函数。实现统一接口：

```c
void Motor_SetPulseUs(uint8_t motor, uint16_t pulse_us);
void Chassis_CommandLegacy(Motion_t motion, uint8_t speed);
void Chassis_Stop(void);
```

并将四电机极性/通道集中配置。

---

# 7. 旧工程行为逻辑

## 7.1 初始化

旧 `control_init()`：

1. 初始化 USART 接收
2. 启动 TIM3 周期读取边缘传感器
3. 启动四路电机 PWM
4. 电机中位并等待约 2 s
5. 启动 ADC2 + DMA

新工程替换为：

- sensor init
- motor safe init
- USART3 vision comm init
- UART4 HWT101 init
- non-blocking FSM init

## 7.2 开局 `shangtai()`

旧行为：

1. 向 BACK 方向逐级加速：`0 → 4 → ... → 56/60附近`
2. 等待左右边缘条件出现
3. 如果 3 s 未触发：反向 GO 15 约 1 s 后再次尝试
4. 触发后逐步减速
5. 停顿
6. `turn_back()`

`shangtai_1()` 是类似的重新上台 / 脱困版本。

### 新工程

保留“尝试上台 → 超时恢复 → 再尝试 → 成功后掉头”的行为意图，改成 FSM 状态和时间戳，不允许 busy loop。

## 7.3 正常巡航

旧逻辑在没有事件时持续：

```text
GO at NORMAL_SPEED = 20
```

触发以下任一事件后退出巡航：

- left edge
- right edge
- 左/右前方红外
- object_flag
- mistake_box_flag
- diaotai_flag
- found_box_flag

新工程建议对应 `SEARCH` / `CRUISE` 状态。

## 7.4 左右边缘避让

旧逻辑：

- 左边缘触发：BACK 30，500 ms → STOP → 右转 90°
- 右边缘触发：BACK 30，500 ms → STOP → 左转 90°

新工程改为 `EDGE_AVOID` 状态，转角最终由 HWT101 yaw 闭环完成。

## 7.5 特殊重新上台条件

旧代码：

```text
left_front == 1 && right_front == 1 && back == 1
    -> GO 10 / 200 ms
    -> shangtai_1()
```

这代表旧车对某种掉台 / 卡台 / 特殊区域的经验规则。

新工程先保留为一个可配置 recovery 条件，但因后部现在变成两个正交光电，需要在实车调试后重新定义该组合逻辑。

## 7.6 错误箱 / 错误目标

旧 `mistake_box_flag == 1`：

1. STOP
2. 等待 100 ms
3. 左转 90°
4. 清 flag

注意：旧头文件注释错误。真实语义是：

- `mistake_box_flag = 1` → 错误目标

## 7.7 精确目标跟踪

旧 `found_box_flag == 1`：

1. 在前方传感器仍检测到目标时调用 `track_pid()`
2. 持续超过约 6 s → `box_lost_flag = 1`
3. 如果未丢失，继续向前直到左右边缘触发
4. 前方仍有目标时 speed 30，否则 speed 20

行为意图：

> 视觉对准目标 → 向目标推进/冲击 → 一直推进到边缘条件出现。

新工程建议拆为：

- `TRACK`
- `APPROACH`
- `ATTACK`
- `TARGET_LOST`

## 7.8 粗方向目标

旧 `object_flag = 1..8`：

- 1 / 2：直接向前；前方检测到物体时 speed 35，否则 20，一直到边缘条件
- 3：右转约 150 ms
- 4：右转约 500 ms
- 5：右转约 650 ms
- 6：左转约 650 ms
- 7：左转约 500 ms
- 8：左转约 150 ms

这些时间值是旧车经验量，不是精确角度。

### 新工程

保留 1~8 粗方向的协议语义，但将 3~8 的“固定毫秒转向”逐步替换成：

```text
object direction -> target yaw delta -> HWT101 yaw feedback -> closed-loop turn
```

---

# 8. 旧视觉串口协议

旧真正使用的视觉口：

- USART2
- PA3 RX / PD5 TX
- 115200, 8N1
- RX DMA + UART IDLE
- 固定缓冲长度 7 Byte

新工程把这类外部视觉 / Jetson 通信迁移到：

- **USART3**
- PB10 TX
- PB11 RX

第一版建议先保持 **115200 8N1** 和旧 7-byte 协议兼容，便于快速迁移验证。

## 8.1 精确目标帧 `0x01`

```text
Byte0 = 0xBB
Byte1 = 0x01
Byte2 = X 方向/符号 pos_X_PN
Byte3 = X 偏差绝对值 pos_X
Byte4 = Y 方向/符号 pos_Y_PN
Byte5 = Y 偏差绝对值 pos_Y
Byte6 = 距离 pos_dis
```

旧逻辑：

- 若 Byte2 / Byte3 不是 `0xFF / 0xFF` → `found_box_flag = 1`
- 若 Byte2 / Byte3 是 `0xFF / 0xFF` → `mistake_box_flag = 1`

旧控制实际主要使用：

- `pos_X_PN`
- `pos_X`

Y 和 distance 被接收但基本未用于控制。

## 8.2 粗方向帧 `0x02`

```text
Byte0 = 0xBB
Byte1 = 0x02
Byte2 = direction
```

`direction`：

- `0xFF` → 无目标
- `0x01 ~ 0x08` → 8 个粗方向

旧逻辑收到该帧时会清 `found_box_flag` 并更新 `object_flag`。

## 8.3 新 UART 接收实现要求

不要逐字照搬旧 F4 的手写 IDLE 回调。G4 HAL 下：

- 优先使用当前 HAL 版本支持的 `HAL_UARTEx_ReceiveToIdle_DMA()`
- 如果当前 HAL/工程不方便，再使用 DMA + IDLE 中断
- 不允许主循环阻塞等待串口
- 解析器和 UART 驱动分离
- 增加长度检查、帧头检查、异常数据保护
- 通信数据结构增加 `last_rx_tick`
- 未来可增加通信 watchdog；当前协议先保持兼容

建议模块：

```text
vision_uart.c/.h
vision_protocol.c/.h
```

---

# 9. 旧 `track_pid()` 行为与已知 bug

旧参数：

```text
TRACK_PID_KP = 0.08
TRACK_PID_KD = 0.19
PWM_LIMIT = 30
TRACK_PID_DEAD_ZONE = 4
```

旧算法先做：

```text
filter_error = 0.7 * old_filter + 0.3 * current_error
```

然后进行 P + D 修正。

### 旧实现存在类型错误

旧代码把：

```c
now_err_x
last_err_x
PWM
```

定义成 `uint32_t`，而 D 项可能为负数，因此存在无符号下溢/突然限幅问题。

### 新工程要求

- error / last_error / filtered_error / controller output 使用 `float` 或明确的有符号类型
- dead-zone 正确处理
- output 对称限幅
- 最终才转换为 motor command
- 控制器不得直接操作 TIM CCR；必须调用 motor/chassis driver

第一版可保留旧 `Kp/Kd/dead_zone/limit` 作为初始调试参数，但做成集中配置。

---

# 10. 旧工程已知错误 / 废逻辑 —— 不要迁移

## 10.1 `box_lost_flag` 清零死代码

旧代码：

```c
if (control_flag.box_lost_flag == 1)
{
    continue;
    control_flag.box_lost_flag = 0;
    control_flag.found_box_flag = 0;
}
```

`continue` 后代码永远不执行。

新工程不得照搬。

## 10.2 不应继续使用的旧内容

- 旧 ADC2 DMA 红外链路
- `left_flag/right_flag` 旧模拟阈值逻辑
- `left_back_flag/right_back_flag` 未形成真实逻辑
- `diaotai_flag` 旧代码中定义但缺乏完整设置链路
- 固定毫秒 90° / 180° 转向作为最终方案
- 业务函数内直接写 TIM CCR
- 大量 `HAL_Delay()` + `while()` 阻塞动作
- F407 的 `Drivers/STM32F4xx_HAL_Driver`
- F407 CMSIS device/startup/system 文件

## 10.3 旧工程目录不同步

旧 `main.c` 包含：

```c
#include "control.h"
```

但源码目录实际主要是：

```text
BSP/inc/chassis_control.h
BSP/src/chassis_control.c
```

旧 Keil `.uvprojx` 中的部分 BSP 路径也与实际文件树不一致。

因此不要以旧 `.uvprojx` 为新工程基底。

---

# 11. HWT101TTL 新增姿态反馈

硬件：

- PC10 → UART4_TX → HWT101 RX
- PC11 ← UART4_RX ← HWT101 TX

用途：

- 获取 yaw
- 后续实现角度闭环
- 替代旧的 `365 ms ≈ 90°`、`427 ms ≈ 180°` 等纯时间转向

### 代码架构要求

先建立：

```c
typedef struct
{
    float yaw_deg;
    float yaw_rate_dps;
    uint32_t last_update_tick;
    bool valid;
} ImuState_t;
```

建议模块：

```text
hwt101.c/.h
yaw_controller.c/.h
```

### 当前限制

**本文件没有给出 HWT101TTL 的确定波特率和数据帧格式。**

因此：

- 如果工程目录中有 HWT101 官方手册/现有驱动，Codex 可以基于它实现
- 如果没有，不要凭记忆猜协议
- 先把 UART4、接收框架和接口结构准备好
- 在 `MIGRATION_REPORT.md` 标记“等待 HWT101 手册/当前波特率确认”

---

# 12. 新工程建议的软件架构

目标不是逐行翻译旧代码，而是：

```text
                    App
                     |
        +------------+-------------+
        |            |             |
      Sensor       Comm          IMU
        |            |             |
  IN1~IN8 GPIO    USART3        UART4
        |            |             |
        +------------+-------------+
                     |
                RobotState
                     |
                ChassisFSM
                     |
          +----------+----------+
          |                     |
      Track/PD              Yaw Control
          |                     |
          +----------+----------+
                     |
              Motion Command
                     |
               Motor Driver
                     |
              TIM2 CH1~CH4
```

## 建议状态机

```c
typedef enum
{
    ROBOT_BOOT = 0,
    ROBOT_WAIT_START,
    ROBOT_CLIMB,
    ROBOT_SEARCH,
    ROBOT_TRACK,
    ROBOT_APPROACH,
    ROBOT_ATTACK,
    ROBOT_EDGE_AVOID,
    ROBOT_TARGET_LOST,
    ROBOT_RECOVERY,
    ROBOT_FAULT
} RobotState_e;
```

每个状态：

- `enter` 时记录 `state_enter_tick`
- 每次主循环只执行一次 step
- 用 `HAL_GetTick()` 判断时间
- 不用忙等
- 可被高优先级安全事件抢占，例如边缘检测 / FAULT

---

# 13. 推荐文件结构

如果当前工程/IDE 允许，建议新建：

```text
App/
├─ Inc/
│  ├─ app_config.h
│  ├─ board_config.h
│  ├─ motor_driver.h
│  ├─ sensor_driver.h
│  ├─ sensor_map.h
│  ├─ vision_uart.h
│  ├─ vision_protocol.h
│  ├─ hwt101.h
│  ├─ track_controller.h
│  ├─ yaw_controller.h
│  └─ chassis_fsm.h
└─ Src/
   ├─ motor_driver.c
   ├─ sensor_driver.c
   ├─ sensor_map.c
   ├─ vision_uart.c
   ├─ vision_protocol.c
   ├─ hwt101.c
   ├─ track_controller.c
   ├─ yaw_controller.c
   └─ chassis_fsm.c
```

如果工程系统无法自动编译 `App/`：

- Keil：把文件加入 Project Group，并加入 `App/Inc` include path
- CubeIDE：加入 source/include path

不要为了省事把所有业务重新塞回 `main.c`。

---

# 14. 集中参数配置

建立 `app_config.h`，至少集中管理：

```c
#define MOTOR_PWM_NEUTRAL_US       1500U
#define MOTOR_PWM_MIN_US           1000U
#define MOTOR_PWM_MAX_US           2000U
#define MOTOR_PWM_PERIOD_US       20000U

#define LEGACY_NORMAL_SPEED          20U
#define LEGACY_IMPACT_SPEED          30U
#define LEGACY_CLIMB_SPEED           65U
#define LEGACY_BACK_SPEED            30U

#define TRACK_KP                    0.08f
#define TRACK_KD                    0.19f
#define TRACK_OUTPUT_LIMIT         30.0f
#define TRACK_DEAD_ZONE             4.0f

#define VISION_UART_BAUD          115200U
#define VISION_FRAME_SIZE             7U
```

HWT101 baud 不要在未确认前乱填成“事实”；若为了编译需要常量，需明确写 TODO 并在报告中标记。

---

# 15. Codex 实施 Phase

## Phase 0 —— 工程体检与最小安全基线

目标：新 G474 空 HAL 工程能稳定编译、下载、调试。

任务：

- 确认 MCU = STM32G474CEU6 / UFQFPN48
- 确认 SWD
- 检查 clock tree
- 不猜 HSE 晶振频率
- 检查所有当前 GPIO 占用
- 未使用 GPIO 安全配置
- 建立 `MIGRATION_REPORT.md`

验收：

- 编译 0 error
- SWD 可连接
- 上电不产生电机危险输出

## Phase 1 —— TIM2 四路电机

目标：只做 PWM 驱动，不做整车逻辑。

任务：

- PA0~PA3 → TIM2 CH1~4
- 50 Hz
- 1 us/tick 优先
- CCR 初始 1500 us
- 创建 motor driver
- 保留旧方向矩阵
- 加 pulse clamp

验收：

- 四路频率均约 50 Hz
- neutral 约 1500 us
- 可单独输出 1000 / 1500 / 2000 us
- 上电默认 neutral

## Phase 2 —— IN1~IN8 数字传感器

任务：

- 配置 8 路 GPIO input
- 若实物 NPN open collector 已确认，使用 Pull-Up / active-low 逻辑
- 软件去抖 / 滤波建议 3~5 ms
- 生成 8-bit raw state + logical state
- 未确认物理 INx ↔ 位置映射时，不得猜

验收：

- 每一路可以独立读取
- 触发和释放没有随机抖动
- 串口/调试器能观察 raw state

## Phase 3 —— USART3 外部视觉 / Jetson

任务：

- PB10/PB11
- 115200 8N1 初始兼容
- DMA + ReceiveToIdle 优先
- 旧 7-byte `0xBB` 协议兼容解析
- parser 与 UART 分层
- 接收超时/非法帧不影响电机安全

验收：

- 能正确解析 0x01 精确目标帧
- 能正确解析 0x02 1~8 粗方向帧
- 非法帧不会越界或锁死

## Phase 4 —— UART4 / HWT101 框架

任务：

- PC10/PC11
- 建立非阻塞接收框架
- 建立 ImuState
- 没有官方协议时只做框架，不猜解析

验收：

- UART4 可收发
- HWT101 参数确认后可以快速接入 parser

## Phase 5 —— 非阻塞底盘状态机

任务：

实现：

- WAIT_START
- CLIMB
- SEARCH
- EDGE_AVOID
- TRACK
- APPROACH
- ATTACK
- TARGET_LOST
- RECOVERY
- FAULT

要求：

- 行为上尽量兼容旧工程
- 但实现不得复制旧阻塞结构
- 所有动作都可以被安全事件打断

验收：

- 主循环无长时间 `HAL_Delay()`
- 无动作 busy-loop
- 状态可通过 debugger / telemetry 观察

## Phase 6 —— HWT101 yaw 闭环替换定时转向

在 HWT101 数据格式和波特率确认后实现。

目标：

- 90° 左/右转按 yaw 误差完成
- 180° 掉头按 yaw 误差完成
- 支持角度 wrap（例如 -180~180 / 0~360）
- 有超时与传感器失效保护
- IMU 无效时禁止无限旋转

---

# 16. 安全优先级

新 FSM 建议采用以下优先级：

```text
FAULT / 电机安全
    > 边缘危险
    > 严重传感器异常
    > 当前目标攻击/跟踪
    > 粗方向搜索
    > 普通巡航
```

出现以下情况立即 `Chassis_Stop()`：

- motor command 越界
- FSM 进入未知状态
- 关键通信结构损坏
- HWT101 闭环转向超过超时
- 用户明确触发停止

不要因为视觉通信暂时丢帧就让电机保持“最后一次高速攻击命令”无限运行。

---

# 17. 编码规范

1. 使用 `enum`，不要继续使用旧 `#define stop 10 / go 11 ...`。
2. GPIO / TIM / UART 句柄只存在驱动层，不直接泄露给 FSM。
3. 不在多个文件里复制 pin/channel 常量。
4. 物理单位放进变量名：`pulse_us`、`yaw_deg`、`speed_dps`。
5. 所有时间使用 `uint32_t tick_ms` 和安全的差值判断：

```c
if ((uint32_t)(HAL_GetTick() - start_tick) >= timeout_ms)
```

6. 中断/DMA callback 只做轻量工作：复制/标记/推进接收，不在 callback 中执行长动作。
7. 对 ISR 与主循环共享的数据使用适当 `volatile` 或临界区，不滥用。
8. 协议解析做长度与边界检查。
9. 重要逻辑写中文/英文简洁注释，解释“为什么”，不要逐行解释语法。
10. 编译 warning 尽可能清零。

---

# 18. 待确认项 —— Codex 不得擅自猜

以下信息目前没有完全确认：

### A. HSE 晶振频率

PF0/PF1 已用于 HSE，但晶振频率未在本文件确认。

**处理**：检查 `.ioc` / 原理图 / BOM。没有信息就报告，不猜。

### B. HWT101TTL 波特率和数据帧格式

**处理**：如果目录中没有官方手册或旧驱动，只建立 UART4 框架和接口，不猜协议。

### C. IN1~IN8 与实际八个物理传感器的位置对应

已确认 MCU pin ↔ IN 网络；未确认 IN 网络 ↔ 机械位置。

**处理**：建立集中 mapping，不硬编码物理语义。

### D. KEY1 / KEY2 哪个是正式启动键

CubeMX 截图：PB6=KEY1，PB7=KEY2。原理图截图能明确看到 `KEY` 网络，但两个按键的最终用途仍需确认。

**处理**：驱动层都配置；FSM 的 START 默认不要擅自绑定，除非 PCB/工程已有明确说明。

### E. STAB-LS61BGS 输出电气细节

产品图确认：棕 V+ / 蓝 GND / 黑 NO / 白 NC，型号为 NPN。  
但在第一次接 MCU 前，仍应通过原厂资料或万用表确认黑色 NO 输出不会把 VIN 电压直接送入 STM32 GPIO。

**处理**：软件可以按 active-low NPN 输入设计，但硬件实测前不要把“电平安全”当作已经验证。

---

# 19. Codex 每次修改后必须输出的报告

在项目根目录维护：

```text
MIGRATION_REPORT.md
```

至少包含：

```text
## 本次完成
- ...

## 修改文件
- ...

## CubeMX / .ioc 配置
- ...

## 编译结果
- ...

## 已验证事实
- ...

## 仍待用户确认
- ...

## 下一步台架测试
1. ...
2. ...
```

不要只说“完成了”，要让用户可以按报告一步一步实测。

---

# 20. 首次交给 Codex 时的建议命令

用户可直接对 Codex 说：

> 先完整阅读 `CODEX_STM32G474_MIGRATION_CONTEXT.md`。检查当前 STM32G474CEU6 空 HAL 工程和 `.ioc`，不要一次性迁移全部旧逻辑。先只执行 Phase 0 和 Phase 1：建立安全基线，并正确配置 TIM2 CH1~CH4 的 50 Hz、1000~2000 us 电机 PWM。所有未知硬件参数不要猜，记录到 `MIGRATION_REPORT.md`。完成后编译并告诉我具体修改了哪些文件、CubeMX 配置是什么、示波器应该测到什么。

当 Phase 0/1 台架验证通过后，再继续 Phase 2。

---

# 21. 最终目标

新 G474 工程最终应实现：

```text
STM32G474CEU6
│
├─ TIM2 CH1~4
│    └─ 四路 50 Hz 电机/电调脉宽控制
│
├─ GPIO IN1~IN8
│    ├─ STAB-LS61BGS 数字光电
│    └─ 左右边缘检测
│
├─ USART3 PB10/PB11
│    └─ Jetson / 视觉 / 上位机
│
├─ UART4 PC10/PC11
│    └─ HWT101TTL yaw 姿态反馈
│
└─ Chassis FSM
     ├─ 上台
     ├─ 搜索
     ├─ 边缘避让
     ├─ 目标跟踪
     ├─ 接近/攻击
     ├─ 目标丢失
     ├─ 脱困
     └─ HWT101 角度闭环转向
```

迁移原则：

> **旧工程保存“比赛行为经验”，新工程重新建立“可维护的 G474 底层和控制架构”。**

