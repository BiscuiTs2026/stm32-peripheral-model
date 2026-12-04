# 板级资源生成

[board.json](../platform/stm32f103/board.json) 描述 Keysking STM32F103C8T6 的逻辑 ID、引脚和资源占用。固件直接编译入库的 `board_f103c8.c`，应用通过 `board_f103c8.h` 使用生成的 ID。普通固件和主机测试构建只需要 C 工具链、CMake 与对应的构建工具。维护板级数据和运行漂移检查需要 Python 3.8 及以上。

## 修改板级数据

在仓库根目录执行以下命令。先用报告检查共享资源，再生成并核对差异。

```sh
python tools/boardgen.py --report
python tools/boardgen.py --write
python tools/boardgen.py --check
git diff -- platform/stm32f103 tools/BOARDGEN.lock
```

将 JSON、两个生成文件和锁文件一并纳入变更。通过 CMake 构建验证固件和主机端 ID 断言。修改接线时，保留已有公共 ID。USART1、USART2、USART3 对应 0、1、2，只有 1 有公开逻辑名 `BOARD_UART_DEBUG`。0 和 2 仍保留已知引脚，供使用数字 ID 的现有调用者使用。TIM2、TIM3、TIM4 的 ID 与定时器号相同。

| 层级 | 字段与约定 |
| --- | --- |
| 顶层 | `schema: "pm-board/1"`、`board`、`generator`、`families`，可选 `constraints`。 |
| 板与生成器 | `board` 记录 ID、名称、MCU、频率、容量及可选封装。生成文件名为 `board_<id>_ids.h` 和 `board_<id>.c`，使用独立 include guard 和 `BOARD_` 前缀。 |
| 外设族 | GPIO、UART、SPI、I2C、ADC、PWM、TIM、TONE、TRACK、ENCODER 各有 C 类型、前缀、ID 范围和有序记录。TIM 的 `count_symbol` 为 `null`，其余族由最大 ID 加一得到 COUNT。 |
| 记录 | `id`、`name`、`kind`、`peripheral`、`pins`、`reserved`、`reason` 都要显式提供。PWM/TONE 引用 `timer_index`，循迹输入引用 `spi_hw_id`，编码器包含 `irqn` 和可空的 `button`。 |
| 引脚 | 按族规定的角色顺序排列，填写 `role`、`port`、`pin` 和可空的 `af`。输入角色和通用 GPIO 要显式记录 `external_pull` 与 `internal_pull_required`。现有 LED 的外部上下拉事实记为 `unknown`。 |
| 元数据 | SPI `dma` 记录已知 RX/TX 通道和依据，`hardware_nss` 记录硬件片选可用性和占用方。I2C `attached[].addr` 表示供 `pm_i2c_*` API 使用的 7 位地址。 |
| 约束 | `timer_role_exclusion` 关联一个定时器与它的 PWM/TONE 输出。可用定时器显式声明 `usage: "counter"` 时，要求约束列出的输出均已保留。 |

每个 ID 槽位都需要一条记录。匿名记录使用 `name: null`，并填写 `reserved: true` 和原因。`pins: null` 表示占用未知，报告会显示 `UNKNOWN_OCCUPANCY`，需要该引脚表时生成会失败。`pins: []` 用于无需引脚的 TIM 记录。工具拒绝重复键、浮点数、未声明的字段及非法 C 标识符。以 `x_` 开头的字段可存放扩展元数据。

本板跨外设族的复用会在报告中列出，例如 PA9 供 USART1 和编码器共享。可用记录在同族内重复占用、PWM 通道冲突、同一定时器的 PWM/TONE 冲突、DMA 重复和请求已被占用的硬件 NSS 都会导致校验失败。共享 TIM2 的 PWM 通道需要遵守运行期同频约束。生成器只编译板级事实，定时器运行期仲裁仍由 `pm_timer_claim()` 负责。

## 校验、复现和 CI

`--report` 和 `--check` 只读。`--write` 在目标目录写临时文件并原子替换，最后写入 `tools/BOARDGEN.lock`。如果替换中断，可再次生成并检查。

输入哈希基于 NFC 规范化、按对象键排序的 UTF-8 JSON，数组保留语义顺序。工具源码哈希统一 BOM、行尾及 Unicode 表示。两份生成物按文件字节校验。检查先比较生成器及输入哈希，再重渲染并比较生成物字节、文件路径和输出哈希。Windows 主机测试、Linux 固件构建、分层作业都运行漂移检查。分层作业确认两份生成物实际参与 `bsp` 扫描。

| 退出码 | 含义 |
| --- | --- |
| 0 | 报告、生成或检查成功 |
| 1 | JSON、资源或引用不符合规范 |
| 2 | 输入、工具、锁或生成物漂移 |
| 3 | 命令用法、锁格式或文件访问错误 |

`--root` 用于指定工程目录，`--input` 和 `--lock` 可覆盖默认路径。生成到临时目录时，同时指定 `--out-dir` 和 `--lock`，复查时传入相同路径。`--version` 输出生成器版本与源码哈希。完整设计见 [实施方案](PM_AutoConfig_实施方案.md)，上板结果见 [回归记录](04-boardgen-validation.md)。
