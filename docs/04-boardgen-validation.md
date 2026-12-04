# Keysking 板级回归记录

2026-12-04，Keysking STM32F103C8T6，ST-Link SWD 电压 3.28 V，CH343 串口 COM9，115200 8N1。对照提交为 `24839b9`。基线和实施版使用同一个上板测试程序链接各自的库，依次烧录并由 STM32CubeProgrammer 校验。demo 和独立 UART 示例另外烧录验证。以下为选取的原始回包；`0` 表示 `PM_OK`。

| 外设 | 命令或动作 | 基线 → 实施版回包 | 对照结论 |
| --- | --- | --- | --- |
| UART / USART2 | 向基线 demo、实施版 demo 和独立示例分别发送 `00 01 0A 0D 41 7E 80 A5 FF` | 三次均为 `TX=00010A0D417E80A5FF RX=00010A0D417E80A5FF`。两版 demo 均有 `Heartbeat hex=68620D0A`。 | 同一负载逐字节一致；独立事件泵可回显。 |
| GPIO | `T` 依次翻转 LED ID 0/1/2，回读 PA6/PA7/PB0；配置 KEY1 不启用内部上拉、KEY2 启用内部上拉，等待 5 ms 后各采样 64 次 | 两版均为 `LED id=0 0/0/0/0 level=0>1 ODR=0>1`、`LED id=1 0/0/0/0 level=0>1 ODR=0>1`、`LED id=2 0/0/0/0 level=0>1 ODR=0>1`、`KEY id=3 open=0 errors=0 high=64/64`、`KEY id=4 open=0 errors=0 high=64/64`。 | 三路输出引脚回读和两路输入静态采样一致。另一次未等待电平稳定的采样中，新版 KEY2 为 63/64。50 秒按键窗口未采到人工按下或释放。 |
| SPI1/2 | `T` 用软件片选模式发送 `A5 5A`，无外接从机 | 两版均为 `SPI id=0 open=0 transfer=0 done=2 rx=FFFF close=0`、`SPI id=1 open=0 transfer=0 done=2 rx=0000 close=0`。 | 初始化、传输完成计数及关闭一致；未测量总线波形和从机数据。 |
| I2C1 | `T` 对 AHT20 地址 `0x38` 写 `AC 33 00`，STOP 后等 80 ms，读取 6 字节 | `AHT20 open=0 write=0/3 read=0/6 raw=189702F5BC14` → `AHT20 open=0 write=0/3 read=0/6 raw=1896F3C5BC1B`。两版均为 `I2C addr=38 read=0/1 data=18`、`I2C addr=70 read=-13/0 data=00`；0x3D 各读回 1 字节，0x3C 返回 NACK。 | 测量流程一致，原始测量字节随采样变化。确认了两个板载器件应答的 7 位地址，OLED 显示功能未测。 |
| ADC1 | `T` 在关闭 SPI1 后读 NTC 和 POT 单通道原始值 | NTC `ADC id=0 open=0 read=0 raw=2270 close=0` → `raw=2272`；POT `ADC id=1 open=0 read=0 raw=2448 close=0` → `raw=2449`。 | 通道与读流程一致；未测绝对精度或多通道扫描。 |
| PWM / 电机 | `T` 初始化 20 kHz 的 TIM2 两路 PWM，设置 250‰ 正向，再滑行停止 | 两版均为 `MOTOR PWM=0/0 open=0 set=0 CCR=900/0 stop=0 CCR=0/0`。 | CCR 回读一致；未测电机实际转动。 |
| 舵机 | `T` 设置 0°、45°、90°、135°、180°，用 TIM4 PSC/CCR3 反算整数微秒 | 两版的 `target` 均为 `500,1000,1500,2000,2500`，`timer_us` 均为 `499,999,1499,1999,2499`。 | 寄存器回归一致，均有约 1 µs 的量化差；未测物理脉宽或舵机位置。 |
| TONE | `T` 初始化、关闭、释放 | 两版均为 `TONE open=0 off=0 close=0`。 | 命令回归一致；未测声学输出。 |
| TRACK | `T` 在释放 SPI2 后读逻辑电平 | 两版均为 `TRACK open=0 read=0 on_line=1 close=0`。 | 静态读回一致；未改变循迹传感器输入。 |
| ENCODER | `T` 在释放 SPI2 后读取静态 AB 和按键状态 | 两版均为 `ENCODER open=0 read=0 ab=0 count=0 button=1 close=0`。 | 静态读回一致；未复跑手动旋转、按压与计数变化。 |

厂商资料给出的 AHT20 7 位地址为 0x38，CH1116 可用 0x3C 或 0x3D。旧文档的 0x70 和 0x7A 对应该板器件的写地址字节。[AHT20 产品手册](https://www.aosong.com/userfiles/files/media/AHT20%20%E8%8B%B1%E6%96%87%E7%89%88%E8%AF%B4%E6%98%8E%E4%B9%A6%20A0%2020201222.pdf#page=8) · [CH1116 数据手册](https://docs.baud-dance.com/assets/files/OLED%E9%A9%B1%E5%8A%A8%E8%8A%AF%E7%89%87%E6%89%8B%E5%86%8C_CH1116-defbfae74f48bf57105d60d9d097c386.pdf#page=19)

使用 Arm GNU 13.3.1 的 Release 构建，demo Flash 从 29,264 B 增至 29,276 B（+12 B），RAM 均为 3,376 B。链接时两版均有同类工具链警告。测试结束后恢复原始 64 KiB Flash，用完整读回确认与备份逐字节一致。

本机还通过 804 项主机断言、生成器回归测试、两份固件 preset 构建及分层检查（0 ERROR，20 条既有 WARN）。生成输入和逐文件哈希见 [BOARDGEN.lock](../tools/BOARDGEN.lock)。
