# STM32 实验室机柜环境监测终端

[English](README.en.md) · [采集与报警](App/Task/SensorTask.c) · [串口记录器](tools/record.py) · [演示数据](tests/demo.txt)

实验室把交换机、路由器和电源装进小机柜后，关门时散热可能变差。值班同学想知道温度是否连续超限、探头数据是否可信，以及恢复发生在什么时候。这个原型使用一块 STM32F103C8T6 做本地判断，一台已有的电脑通过 USB 串口记录数据。无需联网，拔掉电脑后板端仍按自己的采样周期运行。离线期间没有历史补传。

![原项目硬件照片，界面以本版本源码为准](https://github.com/user-attachments/assets/d9131027-49c3-449e-8b2f-25f76bf9a02f)

> 课程设计 / 毕业项目原型。阈值为演示选择，需按现场要求调整。原图展示基础硬件。新版尚待 Keil 整机构建、烧录和实物校准，不用于关键设备保护。

## 1. 先跑一次离线演示

在仓库根目录运行 Python 3，回放不依赖第三方库。输出文件以追加模式写入，建议第一次使用空文件。

~~~sh
python tools/record.py --replay tests/demo.txt --out demo.csv
python tools/oled.py 0
~~~

打开 CSV，按 seq 查看这组**合成数据**。第 1、2 条升温采样仍为 NORMAL，序号 3 是第三次 40 ℃，切换 HOT。序号 4 的 ADC 为 4095，状态变成 NTC_RANGE，温度列为空。序号 5、6 已降至 30 ℃，仍保留高温记忆，7 才解除。9 表示 DMA 无新数据，缺少 8，因此 sequence_break 为 1。回放直接读取状态字段，板端决策另由 C 测试验证。

received_utc 是电脑收到记录的时间，回放时为运行脚本的时间。event 标记本次记录的 START 和状态 CHANGE。序号断点可能来自丢包、重启、重复帧或跳号，单靠这一列无法定位原因。串口完全静默时工具会继续等待，没有离线告警。

## 2. 硬件与启动

| 功能 | 接线及假设 |
|---|---|
| 主控 | STM32F103C8T6，使用原工程时钟配置，SWD 下载 |
| 光敏分压 | PA0 / ADC1 IN0，ADC 越低显示越亮。百分比是相对值，不等同于 lux |
| 温度分压 | PA1 / ADC1 IN1，3.3 V 经 10 kΩ 上拉至采样点，10 kΩ B3950 NTC 接地，参考电压与分压供电一致 |
| OLED | I²C1 重映射 PB8 SCL、PB9 SDA，7 位地址 0x3C，HAL 传入 0x78 |
| 按键 | PB0 切换显示，PB11 切换 LED 使能，内部上拉，按下接地 |
| 状态灯 | PA6，低电平有效。默认使能，静音后仍记录状态 |
| 串口 | USART1 PA9 TX 接转换器 RX，PA10 RX 接 TX，3.3 V TTL，共地，115200 8N1 |

1. 打开 [Keil 工程](MDK-ARM/RTOS_Test1.uvprojx)，安装对应 STM32F1 设备包，按项目选择兼容 RVDS ARM_CM3 移植层的工具链。先 Rebuild，再通过 ST-Link 下载。新增算法为头文件，无需添加源文件组。
2. 开机等第一批数据，检查明暗变化、温度方向、按键与 LED 极性。若模块自带分压，先核对阻值和方向。
3. 执行下列命令。端口示例为 COM3，Linux 可用 /dev/ttyUSB0。录制时用 Ctrl+C 退出后再运行控制工具，避免争用端口。

~~~sh
python -m pip install pyserial
python tools/record.py --port COM3 --out events.csv
python tools/oled.py 0 --port COM3
python tools/oled.py 1 --port COM3
~~~

## 3. 数据通路和调度

~~~mermaid
flowchart LR
    A[ADC1] --> B[DMA circular]
    B --> C[Half/full callback]
    C --> D[SensorTask]
    D --> E[PA6 LED]
    D -->|4 items| F[ScreenTask]
    D -->|10 items| G[CommTask]
    F --> H[OLED]
    G --> I[USART1 to CSV]
    J[InputTask] --> K[g_ctrl]
    L[UART RX] --> K
    K --> D
    K --> F
~~~

| 任务 | CMSIS 优先级数值 / 栈字节 | 工作方式 |
|---|---|---|
| InputTask | 40 / 512 | 每 20 tick 扫描，稳定时间大于 20 tick 才更新 |
| SensorTask | 32 / 512 | 1 kHz 内核节拍下每 500 tick 读取最新均值，驱动 LED 后分别投递 |
| CommTask | 24 / 1024 | 等待队列，用有界格式化和 100 ms 发送超时输出 |
| ScreenTask | 16 / 512 | 等待队列，关屏只清屏一次，继续消耗消息 |

[AD.c](Hardware/AD.c) 使用 40 个半字的循环缓冲区。每半区有 10 组光照和温度。回调只读已完成半区，两个均值打包成对齐的 32 位字，另用更新计数检测停滞。任务读取的是最近一组均值，并没有对整个 500 ms 窗口积分。中断需在 DMA 回绕覆盖该半区前完成，实板应测量最坏中断延迟。更新计数与均值分开读取，边界上可能相差一次回调。

[消息结构](App/Task/sensor.h) 固定 12 字节。原队列按 12 字节复制较小对象，存在越界风险。当前按 sizeof 创建队列，并检查结构大小以匹配 CubeMX 配置。重新生成后复核 freertos.c。两个队列非阻塞投递，满时丢新样本，调试器可查看 screenDrops、commDrops 和 txErrors。屏幕故障不会阻止采集任务直接更新 LED，但原 OLED 驱动仍有无限等待调用。

## 4. 温度与告警

[monitor.h](App/Task/monitor.h) 每隔 5 ℃ 存一个 ADC 节点，共 19 点。用 R = 10000 × ADC / (4095 − ADC)，再按 1/T = 1/298.15 + ln(R/10000)/3950 得到理想温度（K）。固件用相邻点整数插值，单位 0.1 ℃。光照只用于辅助观察，关柜后变暗很常见，不能单独证明开关门或故障。

| 编码 | 状态 | 判断及恢复 |
|---|---|---|
| 0 | NORMAL | 未锁存高温，包含连续确认阶段 |
| 1 | HOT | 连续 3 次 ≥35.0 ℃ 进入，连续 3 次 ≤32.0 ℃ 解除。中间值重置连续次数，保留已有状态 |
| 2 | ADC_INIT | 校准或启动失败，本次运行保持故障，检查后复位 |
| 3 | DMA_STALE | 读取时更新计数未变，恢复更新后重新判断 |
| 4 | NTC_RANGE | ADC 超出 462–3495，可能为断线、短路或超出模型范围，无法直接判定根因 |

故障立即覆盖正常判定并清空连续计数，保留之前的高温锁存。使能时任意非零状态点亮 PA6。阈值持续满足且调度正常时，从越限到第三次采样理论约 1–1.5 s，未计探头热惯性。显示关闭不影响报警。没有蜂鸣器联动、联网或板载存储。

## 5. 串口协议

上行替换旧版人类可读行，旧解析脚本需要升级。每行 ASCII，以 CR LF 结束。

~~~text
ENV1,3,1419,400,46,1,1
~~~

依次为版本、32 位无符号采集序号、NTC 原始均值、温度乘十、相对亮度、状态码、LED 使能。状态 2/3 的传感器字段无效，状态 4 的温度无效。无效字段用 0 占位，记录器将无效温度和亮度留空。上行无 CRC，范围检查无法发现所有位错误。

下行仅控制显示，按 HEX 发送，不追加其他字符。

| 格式 | 关屏 | 开屏 |
|---|---|---|
| 兼容 | AA 00 FF 0D 0A | AA 01 FF 0D 0A |
| CRC-8 | A5 00 59 0D 0A | A5 01 5E 0D 0A |

[解析器](Hardware/control_rx.h) 收到完整帧才提交。新格式对头和参数计算 CRC-8/SMBUS，多项式 0x07，初值与最终异或为 0，无反射。字节间隔达到 50 ms 时在下一个字节到达时丢弃旧帧，错误字节可成为新帧头。无应答和身份认证，旧格式的合法状态翻转无法识别。

## 6. 验证与现场验收

~~~sh
gcc -std=c11 -Wall -Wextra -Werror -IHardware tests/control_test.c -o rx_test
./rx_test
gcc -std=c11 -Wall -Wextra -Werror -IApp/Task tests/monitor_test.c -lm -o monitor_test
./monitor_test
python tests/replay.py
~~~

Windows PowerShell 可给可执行文件名加 .exe。回放测试有意注入两行坏数据，会打印两条 Invalid ENV1 report。见 [CI](.github/workflows/uart.yml)。

- 主机已验证 5,098 个非法单字节变体及恢复、16 个截断位置组合、连续帧、超时和计时回绕。
- 扫描 4,096 个 ADC 码，模型有效区间内最大算法偏差 0.16749 ℃。未包含器件公差、热耦合、参考源和 ADC 误差。
- ARM GCC 已单独编译 SensorTask、CommTask、ScreenTask、AD、Serial、app_state。完整 Keil 链接、栈余量和长时间运行仍待实测。
- 上板验收建议用可调电阻代替探头。依次模拟 25、40、33、30 ℃ 并保存 CSV。关屏重做一次，再测试探头断开、按键静音及恢复。用调试器核对队列丢弃计数和任务栈余量，记录测试时长与固件版本。
