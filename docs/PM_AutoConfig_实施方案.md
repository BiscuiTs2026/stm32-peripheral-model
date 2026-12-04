# PM 板级数据自动配置（PM_AutoConfig）实施方案

> 基线：`BiscuiTs2026/stm32-peripheral-model`，HEAD `24839b97915029cd28f5788ce5a54e65da37f8bc`（`feat(adc): 新增 pm_adc_scan 多通道扫描+DMA 模型 (v0.10.0)`）。
> 本方案所有对仓库事实的引用都带文件路径与行号，行号以该 HEAD 为准。

---

## 一、目标与非目标

### 1.1 目标

1. 把 `platform/stm32f103/board_f103c8.h` / `.c` 里的板级事实收敛到一份机器可读、可 diff、可校验的 `board.json`。
2. 由 `tools/boardgen.py` 生成 ID 枚举与全部现有引脚表，生成物提交入库；消费者构建**不运行生成器、不需要 Python**。
3. 生成器只做「枚举 + 校验 + 渲染」，不做回溯搜索、不做自动重编号、不生成 HAL 初始化代码。
4. 建立可复现的漂移闸门：同一输入两次运行输出逐字节一致；CI 重生成后与入库文件逐字节 diff，不为空即失败。
5. 把「未知资源」表达成显式状态，禁止把缺失字段默认成 0 / false / 空闲（与契约 §22.2 的 `UNSET` 语义同构，见 `docs/00-contract.md:1282–1287`）。

### 1.2 v1 支持范围

| 外设族 | v1 做什么 | 依据 |
| --- | --- | --- |
| GPIO | 生成 `board_gpio_id_t` 与 `s_gpio_map[]`；引脚、外部上拉事实入库 | `platform/stm32f103/board_f103c8.h:11–18`、`platform/stm32f103/board_f103c8.c:9–20` |
| UART | 生成 `board_uart_id_t`（含 `USART1=0` 空洞、`BOARD_UART_DEBUG=1`、`COUNT=3`）与 UART 引脚表；替换 port 里硬编码的 PA9/PA10、PA2/PA3、PB10/PB11 | `platform/stm32f103/board_f103c8.h:20–24`、`src/port/stm32f1/pm_port_stm32f1.c:211–233` |
| SPI | 生成 `board_spi_id_t` 与 SCK/MISO/MOSI 表；记录 DMA1 通道占用与 NSS 不可用事实 | `platform/stm32f103/board_f103c8.h:26–37`、`platform/stm32f103/board_f103c8.c:22–30`、`src/port/stm32f1/pm_port_stm32f1.c:461–468` |
| I2C | 生成 `board_i2c_id_t` 与 SCL/SDA 表；板载器件地址只作元数据 | `platform/stm32f103/board_f103c8.h:39–46`、`platform/stm32f103/board_f103c8.c:32–39` |
| ADC | 生成 `board_adc_id_t` 与 `(port, pin, ADC_CHANNEL_n)` 表 | `platform/stm32f103/board_f103c8.h:48–55`、`platform/stm32f103/board_f103c8.c:41–49` |
| PWM | 生成 `board_pwm_id_t` 与 `(port, pin, TIMx, TIM_CHANNEL_n, timer_index)` 表 | `platform/stm32f103/board_f103c8.h:57–68`、`platform/stm32f103/board_f103c8.c:51–64` |
| TIM | 只生成 `board_timer_id_t`（值即定时器号 2/3/4，无 `COUNT`），不生成运行时表 | `platform/stm32f103/board_f103c8.h:70–79` |
| TONE | 生成 `board_tone_id_t` 与 `(port, pin, TIMx, timer_index)` 表 | `platform/stm32f103/board_f103c8.h:81–87`、`platform/stm32f103/board_f103c8.c:66–74` |
| TRACK | 生成 `board_track_id_t` 与 `(port, pin, spi_hw_id)` 表 | `platform/stm32f103/board_f103c8.h:89–94`、`platform/stm32f103/board_f103c8.c:76–84` |
| ENCODER | 生成 `board_encoder_id_t` 与 A/B/IRQn/按键表 | `platform/stm32f103/board_f103c8.h:96–104`、`platform/stm32f103/board_f103c8.c:86–98` |

补充边界：

- **UART 引脚数据化是本方案唯一新增的 port 行为改动**：当前 `uart_gpio_init()` 用 `if (idx == 0u) ... else if (idx == 1u) ... else ...` 硬编码三组引脚（`src/port/stm32f1/pm_port_stm32f1.c:211–233`）。M2 把它改成消费生成的 `pm_f1_uart_ctx_t`，使「换板只改表」对 UART 也成立；该改动与生成物同 PR、可单独回滚。
- 定时器与 DMA **只做冲突诊断**：不做自动分配，不改变 `pm_timer_claim()`（`docs/00-contract.md:1090–1108`）与 PWM 兄弟通道同频判据（`docs/00-contract.md:710–712`、`1110–1127`）。
- DMA 只登记已有可信数据：SPI1 = `DMA1_Channel2/3`、SPI2 = `DMA1_Channel4/5`（`src/port/stm32f1/pm_port_stm32f1.c:461–468`、`812–829`）。ADC 扫描的 DMA 只有主机 mock、F1 端口实现不在本仓（`README.md:67`、`552`），**不登记、不推断**。

### 1.3 非目标（v1 明确不做）

| 不做 | 理由 / 依据 |
| --- | --- |
| 不生成 HAL 初始化代码、不生成 `HAL_GPIO_Init` / `HAL_TIM_PWM_Init` 调用 | 生成器只产出数据表；HAL 调用留在 port（`src/port/stm32f1/pm_port_stm32f1.h:1–6`、`docs/00-contract.md:55–62`） |
| 不生成时钟树、不配置 RCC | 时钟启动属于 `platform/` 与 `pm_platform`，不在板级表职责内（`docs/01-layering.md:78–89`） |
| 不生成 ISR、不生成 NVIC 配置 | `irqn` 只作为表字段被 port 消费；ISR 与模块开关的约束见 `docs/00-contract.md:1042–1044` |
| 不替代 `pm_timer_claim()` | 仲裁是运行期语义，生成器只做静态冲突诊断（`docs/00-contract.md:1090–1108`） |
| 不做运行期分配、不引入 `malloc` | 生成物全部 `static const`；契约 §4（`docs/00-contract.md:106–124`） |
| 不做热插拔、不做运行期重新生成 | 契约 §1 非目标（`docs/00-contract.md:13–19`） |
| 不做自动重编号、不做回溯搜索 | 裁决 3：ID 首次分配权归人；v1 求解只做枚举与冲突报告 |
| 不生成第二套与 `pm_*` 并列的公共 API | 生成物命名空间固定 `BOARD_`；`pm_*` 是模型 API 保留前缀 |

### 1.4 术语

- **记录（entry）**：`board.json` 中的一条逻辑资源，例如 `BOARD_GPIO_KEY1`。
- **族（family）**：一类逻辑 ID，例如 GPIO、UART、PWM。
- **匿名记录**：`name: null` 的记录，只占 ID、不生成枚举名；UART 的 0/2 就是匿名记录。
- **生成物**：`board_f103c8_ids.h` 与 `board_f103c8.c`，由生成器产生、提交入库。
- **薄壳**：手写的 `board_f103c8.h`，只保留注释、include 与生成 ID 头的包含。

---

## 二、架构位置

### 2.1 目录落点

```
platform/stm32f103/
├── board.json                  # 人写：唯一逻辑真源
├── board_f103c8.h              # 人写：薄壳（注释 + include）
├── board_f103c8_ids.h          # 生成：全部 ID 枚举
├── board_f103c8.c              # 生成：全部引脚表 + ctx 定义
├── pm_platform.h/.c            # 不动
├── stm32f1xx_hal_conf.h        # 不动
├── stm32f103c8.ld              # 不动
└── startup_stm32f103xb.s       # 不动

tools/
├── boardgen.py                 # 人写：生成器（单文件，模板内嵌）
├── BOARDGEN.lock               # 生成：锁文件（哈希清单）
└── check_layering.py           # 不动（README.md:719–725）
```

### 2.2 `.arch-roles` 中的角色

| 路径 | 角色 | 依据 |
| --- | --- | --- |
| `platform/stm32f103/board_f103c8.h` | `bsp` | `.arch-roles:40`：`platform/stm32f103/board_* = bsp` |
| `platform/stm32f103/board_f103c8_ids.h` | `bsp` | 同上；文件名以 `board_` 开头，命中该规则 |
| `platform/stm32f103/board_f103c8.c` | `bsp` | 同上 |
| `platform/stm32f103/board.json` | 概念上属于板级数据；**不参与**分层判定 | 检查器只遍历 `.c/.h`（`tools/check_layering.py:457–480`） |
| `tools/boardgen.py` | 不属于四层中的任何一层 | Python 工具，不被编译、不被链接、不被固件引用 |
| `tools/BOARDGEN.lock` | 元数据 | 同上 |

**命名是承重的**：`match_role()` 按 `.arch-roles` 的书写顺序取第一条命中（`tools/check_layering.py:426–432`）。`platform/stm32f103/board_* = bsp` 在 `.arch-roles:40`，`platform/* = glue` 在 `.arch-roles:43`；只有文件名以 `board_` 开头，才会先命中 `bsp`。若生成物命名为 `f103c8_ids.h` / `f103c8_pins.c`，会被第 43 行判成 `glue`，而 `glue` 定义 `static const ... BOARD_*/GPIO_PIN_*/GPIOx` 资源表会被 `find_board_tables()` 报为「胶水层定义板级资源表」（`tools/check_layering.py:1048–1067`）。因此生成物必须保留 `board_` 前缀。

### 2.3 生成器不属于四层架构

生成器是**构建期/维护期工具**，与 `tools/check_layering.py` 同类：

- 不放进 `src/`，不被 `CMakeLists.txt` 的 `pm_core` / `pm_port_stm32f1` 编译（`CMakeLists.txt:84–127`）；
- 不被任何 `#include` 引用；
- 消费者构建（`add_subdirectory` + `target_link_libraries(app PRIVATE pm)`，`README.md:267–299`）完全不感知它；
- 在文档里划界：`docs/01-layering.md` 的目录树与职责表把它列为「tools：构建期工具，不属于四层」；`docs/00-contract.md` §2 的依赖矩阵保持不变，只在 §2 末尾补一句「板级数据与生成物属于 bsp；生成器是工具」。

### 2.4 为什么生成物必须落在 `platform/stm32f103/`，不能放 `build/`

| 放在 `build-gen/` 的后果 | 证据 |
| --- | --- |
| 分层检查直接跳过 | `.arch-roles:9`：`ignore = build-*/`；`tools/check_layering.py:409–423` 的 `is_ignored()` 会让 `iter_files()` 不遍历该目录（`457–476`） |
| Git 根本不提交 | `.gitignore:2`：`build*/`；生成物不入库，CI 的「重生成后逐字节 diff」没有比较对象 |
| 消费者构建仍需生成器 | 违反裁决 1：消费者构建不运行生成器、不需要 Python |
| 生成物无法被 port 以稳定路径 include | `CMakeLists.txt:120–124` 只把 `${PM_PLATFORM}` 加入 port 的 include 路径；`build-*/` 不在其中 |

因此生成物固定落 `platform/stm32f103/`，与手写薄壳同目录，由 `CMakeLists.txt:115–119` 的 `pm_port_stm32f1` 直接编译。

### 2.5 生成物与 port 的接缝

- 生成 `.c` 包含 `board_f103c8.h` 与 `pm_port_stm32f1.h`，只定义表与 `pm_f1_*_ctx` 对象；
- `pm_f1_*_ctx` 的 `extern` 声明保留在 `src/port/stm32f1/pm_port_stm32f1.h:23–24、42、58、72、90、105、121、142`，生成物只提供定义；
- 不新增公共头，不改 `include/pm/`；APP 仍只 include `board_f103c8.h`（`README.md:304–307`）。

---

## 三、`board.json` 规范

### 3.1 设计原则

1. **只写事实，不写运行期策略**：`mode / speed / pull` 中的 `mode` 与 `speed` 是 `pm_gpio_cfg_t` 的调用方配置（`README.md:368–374`），不是板级事实，**不放进 `board.json`**；只记录板上的外部上拉/下拉与「端口必须开内部上拉」这类电气事实。
2. **缺省不是 0**：`reserved`、`name`、`pins`、`reason` 都是必填键；没有「不写就是 false / 空闲」的默认。与契约 §22.2 的 `UNSET` 语义同构（`docs/00-contract.md:1282–1287`）。
3. **未知不是空闲**：`pins: null` 表示「不知道这个资源占了哪些引脚」，必须配 `reserved: true` 与非空 `reason`；`pins: []` 表示「已知它不直接占引脚」（如 TIM 记录）。两者不可混用。
4. **字段分两类**：`id / name / kind / pins / peripheral / timer_index / spi_hw_id / irqn / button` 参与生成；`notes / dma / attached / hardware_nss / external_pull / internal_pull_required / reason` 只参与校验、冲突报告与文档，不生成 C 字段。
5. **严格键集**：未知键默认报错（防止 `reserverd` 这类拼写错误被静默忽略）；需要扩展时只允许 `x_` 前缀键，生成器忽略。

### 3.2 顶层字段

| 字段 | 类型 | 必填 | 取值 / 说明 |
| --- | --- | --- | --- |
| `schema` | string | 是 | 固定 `"pm-board/1"` |
| `board` | object | 是 | 板卡元数据，见 3.3 |
| `generator` | object | 是 | 生成物文件名与命名空间，见 3.3 |
| `families` | object | 是 | 键为族名；v1 允许 `gpio / uart / spi / i2c / adc / pwm / timer / tone / track / encoder` |
| `constraints` | array | 否 | 非引脚型的静态约束，见 3.7 |

### 3.3 `board` 与 `generator`

`board`：

| 字段 | 类型 | 必填 | 本例值 | 依据 |
| --- | --- | --- | --- | --- |
| `id` | string | 是 | `"f103c8"` | 生成物文件名 |
| `display_name` | string | 是 | `"KEYSKING STM32F103C8T6"` | `platform/stm32f103/board_f103c8.h:2` |
| `mcu` | string | 是 | `"STM32F103C8T6"` | `README.md:7` |
| `package` | string | 否 | `"LQFP48"` | 板卡封装；仅文档 |
| `clock_hz` | integer | 是 | `72000000` | `README.md:7`、`94` |
| `flash_bytes` | integer | 是 | `65536` | `README.md:7` |
| `ram_bytes` | integer | 是 | `20480` | `README.md:7` |

`generator`：

| 字段 | 类型 | 必填 | 本例值 | 说明 |
| --- | --- | --- | --- | --- |
| `id_header` | string | 是 | `"board_f103c8_ids.h"` | 生成 ID 头文件名 |
| `pin_source` | string | 是 | `"board_f103c8.c"` | 生成表源文件名 |
| `header_guard` | string | 是 | `"BOARD_F103C8_IDS_H"` | 生成 ID 头 guard |
| `prefix` | string | 是 | `"BOARD_"` | 所有生成枚举/宏的前缀；禁止 `pm_` |

### 3.4 族对象

| 字段 | 类型 | 必填 | 说明 |
| --- | --- | --- | --- |
| `kind` | string | 是 | 必须等于族键 |
| `enum_type` | string | 是 | 例如 `board_gpio_id_t` |
| `enum_prefix` | string | 是 | 例如 `BOARD_GPIO_`；生成名必须以此开头 |
| `count_symbol` | string \| null | 是 | 例如 `BOARD_GPIO_COUNT`；TIM 族必须为 `null` |
| `id_range` | [int, int] | 是 | 闭区间；v1 统一 `[0, 255]`，TIM 为 `[2, 4]` |
| `mock_bound` | object \| null | 否 | `{ "file": "tests/host/pm_port_mock.h", "macro": "MOCK_GPIO_COUNT", "counts": "pin_id" }`；`counts` 取 `pin_id / hw_id / channel` |
| `port_index_base` | integer | 条件 | 仅 `timer` 族：PWM/TONE 的 `timer_index` 下界，本例 `2` |
| `port_index_count` | integer | 条件 | 仅 `timer` 族：port 的稠密数组长度，本例 `3`（`src/port/stm32f1/pm_port_stm32f1.c:1462–1464`） |
| `hardware_nss` | object | 否 | 仅 `spi` 族：`{ "available": false, "reason": "...", "occupied_by": [...] }` |
| `entries` | array | 是 | 记录数组；必须按 `id` 升序书写 |

### 3.5 记录对象

| 字段 | 类型 | 必填 | 说明 |
| --- | --- | --- | --- |
| `id` | integer | 是 | 逻辑 ID；人分配，生成器不得改 |
| `name` | string \| null | 是 | 完整 C 标识符；`null` = 匿名记录（只占 ID） |
| `kind` | string | 是 | 等于族名 |
| `peripheral` | object \| null | 是 | `{ "instance": "USART2" }`、`{ "instance": "TIM2", "channel": "CH1" }`、`{ "instance": "ADC1", "channel": "IN4" }`；GPIO/TRACK/ENCODER 为 `null` |
| `pins` | array \| null | 是 | `null` = 未知；`[]` = 已知不直接占引脚；否则为引脚对象数组，见 3.6 |
| `timer_index` | integer | 条件 | PWM/TONE 必填；必须引用一个 `timer` 记录的 `id` |
| `spi_hw_id` | integer | 条件 | TRACK 必填；必须引用一个 `spi` 记录的 `id` |
| `irqn` | string | 条件 | ENCODER 必填；必须是安全标识符（`^[A-Za-z_][A-Za-z0-9_]*$`），禁止 `(`、`)`、`;`、`{`、`}` |
| `button` | object \| null | 条件 | ENCODER 必填；`null` 或引脚对象（`role: "encoder_button"`） |
| `usage` | string \| null | 否 | UART 可用 `"debug"`；同一族至多一条 |
| `dma` | object | 否 | SPI：`{ "rx": "DMA1_Channel2", "tx": "DMA1_Channel3", "source": "src/port/stm32f1/pm_port_stm32f1.c:463–464" }`；只做冲突诊断 |
| `attached` | array | 否 | I2C：`[{ "addr": "0x7A", "device": "OLED CH1116" }, ...]`；只作文档 |
| `reserved` | boolean | 是 | 是否保留 / 不对外使用；**无默认值** |
| `reason` | string \| null | 条件 | `reserved: true` 或 `name: null` 时必须非空；否则可为 `null` |
| `notes` | string | 否 | 人类可读说明；不参与生成 |

### 3.6 引脚对象

| 字段 | 类型 | 必填 | 取值 / 说明 |
| --- | --- | --- | --- |
| `role` | string | 是 | `gpio / uart_tx / uart_rx / sck / miso / mosi / scl / sda / adc_in / pwm / tone / track / encoder_a / encoder_b / encoder_button` |
| `port` | string | 是 | `A / B / C / D`（本板只出现 A、B） |
| `pin` | integer | 是 | `0..15` |
| `af` | string \| null | 否 | 复用功能标签，例如 `"SPI1_SCK"`、`"TIM2_CH1"`、`"USART2_TX"`、`"ADC1_IN4"`；纯 GPIO/音调/按键填 `null` |
| `external_pull` | string | 条件 | `up / down / none / unknown`；所有输入类引脚必须显式给出，**不允许省略** |
| `internal_pull_required` | boolean | 条件 | 输入类引脚必须显式给出；端口必须开内部上拉时为 `true` |

> `external_pull: "unknown"` 是合法值，表示「不知道板上有没有外部电阻」；它不等于 `none`。这是「未知不得视为空闲/无上拉」的落点。

关于 `af` / `remap` / `mode` / `speed` 的落点：

- `af` 放在**引脚对象**，因为它描述的是「这个引脚在这个角色下的复用功能」；同一条记录的不同引脚可以有不同的 `af`（如 SPI 的 SCK/MISO/MOSI）。
- `remap` 不设逐条字段：本板没有使用 AFIO 重映射；唯一的「不可重映射」事实是 TIM2 的 PA0/PA1（`platform/stm32f103/board_f103c8.h:71–74`），写在 `BOARD_TIM_2` 的 `notes` 与 `constraints` 中。
- `mode` / `speed` 不写入 `board.json`：它们是 `pm_gpio_cfg_t` 的运行期配置（`README.md:368–374`），不是板级事实；写进来会与模型 API 形成第二份真源。
- `pull` 拆成 `external_pull`（板级事实）与 `internal_pull_required`（端口必须开的内部上拉）；两者都只对输入类引脚必填。

### 3.7 `constraints`

用于表达**不是引脚重叠**、但静态可判定的互斥：

| 字段 | 类型 | 必填 | 说明 |
| --- | --- | --- | --- |
| `id` | string | 是 | 约束标识 |
| `kind` | string | 是 | v1 只允许 `timer_role_exclusion` |
| `members` | array | 是 | 记录引用，格式 `族:名字` 或 `timer:2` |
| `rule` | string | 是 | v1 只允许 `counter_excludes_output` |
| `reason` | string | 是 | 必须引用契约或数据事实 |

本例只有一条：TIM2 上 PA0/PA1 没有重映射，自由运行计数与电机 PWM 不能共存（`platform/stm32f103/board_f103c8.h:70–74`、`docs/00-contract.md:1081–1088`）。

### 3.8 类型与取值域汇总

- 整数：JSON number，必须是整数（禁止 `1.0`、`1e0`）；范围见 `id_range`。
- 字符串：UTF-8，禁止控制字符；C 标识符 `^[A-Za-z_][A-Za-z0-9_]*$`。
- 布尔：只能是 `true` / `false`。
- 数组：保持语义顺序；`pins` 内顺序固定为 `role` 的规范顺序（GPIO；UART TX→RX；SPI SCK→MISO→MOSI；I2C SCL→SDA；PWM/TONE 单引脚；ENCODER A→B；button 单独字段）。
- 记录顺序：每个 `entries` 必须按 `id` 升序，且 `0..max(id)` 每个整数恰好一条记录（允许匿名记录填空洞）。

### 3.9 完整示例文件（与 `board_f103c8.h` / `.c` 现值逐项一致）

```json
{
  "schema": "pm-board/1",
  "board": {
    "id": "f103c8",
    "display_name": "KEYSKING STM32F103C8T6",
    "mcu": "STM32F103C8T6",
    "package": "LQFP48",
    "clock_hz": 72000000,
    "flash_bytes": 65536,
    "ram_bytes": 20480
  },
  "generator": {
    "id_header": "board_f103c8_ids.h",
    "pin_source": "board_f103c8.c",
    "header_guard": "BOARD_F103C8_IDS_H",
    "prefix": "BOARD_"
  },
  "families": {
    "gpio": {
      "kind": "gpio",
      "enum_type": "board_gpio_id_t",
      "enum_prefix": "BOARD_GPIO_",
      "count_symbol": "BOARD_GPIO_COUNT",
      "id_range": [0, 255],
      "mock_bound": {
        "file": "tests/host/pm_port_mock.h",
        "macro": "MOCK_GPIO_COUNT",
        "counts": "pin_id"
      },
      "entries": [
        {
          "id": 0,
          "name": "BOARD_GPIO_LED_BLUE",
          "kind": "gpio",
          "peripheral": null,
          "pins": [
            { "role": "gpio", "port": "A", "pin": 6, "af": null }
          ],
          "reserved": false,
          "reason": null,
          "notes": "PA6，蓝色 LED"
        },
        {
          "id": 1,
          "name": "BOARD_GPIO_LED_GREEN",
          "kind": "gpio",
          "peripheral": null,
          "pins": [
            { "role": "gpio", "port": "A", "pin": 7, "af": null }
          ],
          "reserved": false,
          "reason": null,
          "notes": "PA7，绿色 LED"
        },
        {
          "id": 2,
          "name": "BOARD_GPIO_LED_RED",
          "kind": "gpio",
          "peripheral": null,
          "pins": [
            { "role": "gpio", "port": "B", "pin": 0, "af": null }
          ],
          "reserved": false,
          "reason": null,
          "notes": "PB0，红色 LED"
        },
        {
          "id": 3,
          "name": "BOARD_GPIO_KEY1",
          "kind": "gpio",
          "peripheral": null,
          "pins": [
            {
              "role": "gpio",
              "port": "B",
              "pin": 12,
              "af": null,
              "external_pull": "up",
              "internal_pull_required": false
            }
          ],
          "reserved": false,
          "reason": null,
          "notes": "PB12，外部 10k 上拉（board_f103c8.h:15）"
        },
        {
          "id": 4,
          "name": "BOARD_GPIO_KEY2",
          "kind": "gpio",
          "peripheral": null,
          "pins": [
            {
              "role": "gpio",
              "port": "B",
              "pin": 13,
              "af": null,
              "external_pull": "none",
              "internal_pull_required": false
            }
          ],
          "reserved": false,
          "reason": null,
          "notes": "PB13，无外部上拉（board_f103c8.h:16）"
        }
      ]
    },
    "uart": {
      "kind": "uart",
      "enum_type": "board_uart_id_t",
      "enum_prefix": "BOARD_UART_",
      "count_symbol": "BOARD_UART_COUNT",
      "id_range": [0, 255],
      "mock_bound": {
        "file": "tests/host/pm_port_mock.h",
        "macro": "MOCK_UART_COUNT",
        "counts": "hw_id"
      },
      "entries": [
        {
          "id": 0,
          "name": null,
          "kind": "uart",
          "peripheral": { "instance": "USART1" },
          "pins": [
            {
              "role": "uart_tx",
              "port": "A",
              "pin": 9,
              "af": "USART1_TX"
            },
            {
              "role": "uart_rx",
              "port": "A",
              "pin": 10,
              "af": "USART1_RX",
              "external_pull": "unknown",
              "internal_pull_required": true
            }
          ],
          "usage": null,
          "reserved": true,
          "reason": "USART1=0 在现有枚举中留空；保持 BOARD_UART_DEBUG=1 不变，不重编号",
          "notes": "引脚来自 uart_gpio_init() 的 USART1 分支（pm_port_stm32f1.c:218–222）"
        },
        {
          "id": 1,
          "name": "BOARD_UART_DEBUG",
          "kind": "uart",
          "peripheral": { "instance": "USART2" },
          "pins": [
            {
              "role": "uart_tx",
              "port": "A",
              "pin": 2,
              "af": "USART2_TX"
            },
            {
              "role": "uart_rx",
              "port": "A",
              "pin": 3,
              "af": "USART2_RX",
              "external_pull": "unknown",
              "internal_pull_required": true
            }
          ],
          "usage": "debug",
          "reserved": false,
          "reason": null,
          "notes": "板载 CH343P（board_f103c8.h:22）"
        },
        {
          "id": 2,
          "name": null,
          "kind": "uart",
          "peripheral": { "instance": "USART3" },
          "pins": [
            {
              "role": "uart_tx",
              "port": "B",
              "pin": 10,
              "af": "USART3_TX"
            },
            {
              "role": "uart_rx",
              "port": "B",
              "pin": 11,
              "af": "USART3_RX",
              "external_pull": "unknown",
              "internal_pull_required": true
            }
          ],
          "usage": null,
          "reserved": true,
          "reason": "BOARD_UART_COUNT=3 覆盖到 USART3；当前无逻辑名，PB10/PB11 为 USART3/BLE 排针",
          "notes": "引脚来自 uart_gpio_init() 的 USART3 分支（pm_port_stm32f1.c:228–233）"
        }
      ]
    },
    "spi": {
      "kind": "spi",
      "enum_type": "board_spi_id_t",
      "enum_prefix": "BOARD_SPI_",
      "count_symbol": "BOARD_SPI_COUNT",
      "id_range": [0, 255],
      "mock_bound": {
        "file": "tests/host/pm_port_mock.h",
        "macro": "MOCK_SPI_COUNT",
        "counts": "hw_id"
      },
      "hardware_nss": {
        "available": false,
        "reason": "SPI1_NSS=PA4 被 NTC 占用，SPI2_NSS=PB12 被 KEY1 占用；只能用 GPIO 软件片选",
        "occupied_by": ["adc:BOARD_ADC_NTC", "gpio:BOARD_GPIO_KEY1"]
      },
      "entries": [
        {
          "id": 0,
          "name": "BOARD_SPI_1",
          "kind": "spi",
          "peripheral": { "instance": "SPI1" },
          "pins": [
            { "role": "sck", "port": "A", "pin": 5, "af": "SPI1_SCK" },
            {
              "role": "miso",
              "port": "A",
              "pin": 6,
              "af": "SPI1_MISO",
              "external_pull": "unknown",
              "internal_pull_required": true
            },
            { "role": "mosi", "port": "A", "pin": 7, "af": "SPI1_MOSI" }
          ],
          "dma": {
            "rx": "DMA1_Channel2",
            "tx": "DMA1_Channel3",
            "source": "src/port/stm32f1/pm_port_stm32f1.c:463–464"
          },
          "reserved": false,
          "reason": null,
          "notes": "PA5/PA6/PA7 与电位器、蓝/绿 LED 复用；本板无空闲 SPI 排针（board_f103c8.h:26–32）"
        },
        {
          "id": 1,
          "name": "BOARD_SPI_2",
          "kind": "spi",
          "peripheral": { "instance": "SPI2" },
          "pins": [
            { "role": "sck", "port": "B", "pin": 13, "af": "SPI2_SCK" },
            {
              "role": "miso",
              "port": "B",
              "pin": 14,
              "af": "SPI2_MISO",
              "external_pull": "unknown",
              "internal_pull_required": true
            },
            { "role": "mosi", "port": "B", "pin": 15, "af": "SPI2_MOSI" }
          ],
          "dma": {
            "rx": "DMA1_Channel4",
            "tx": "DMA1_Channel5",
            "source": "src/port/stm32f1/pm_port_stm32f1.c:466–467"
          },
          "reserved": false,
          "reason": null,
          "notes": "PB13/PB14/PB15 与 KEY2、循迹、编码器按键复用（board_f103c8.h:26–32）"
        }
      ]
    },
    "i2c": {
      "kind": "i2c",
      "enum_type": "board_i2c_id_t",
      "enum_prefix": "BOARD_I2C_",
      "count_symbol": "BOARD_I2C_COUNT",
      "id_range": [0, 255],
      "mock_bound": {
        "file": "tests/host/pm_port_mock.h",
        "macro": "MOCK_I2C_COUNT",
        "counts": "hw_id"
      },
      "entries": [
        {
          "id": 0,
          "name": "BOARD_I2C_1",
          "kind": "i2c",
          "peripheral": { "instance": "I2C1" },
          "pins": [
            {
              "role": "scl",
              "port": "B",
              "pin": 6,
              "af": "I2C1_SCL",
              "external_pull": "unknown",
              "internal_pull_required": true
            },
            {
              "role": "sda",
              "port": "B",
              "pin": 7,
              "af": "I2C1_SDA",
              "external_pull": "unknown",
              "internal_pull_required": true
            }
          ],
          "attached": [
            { "addr": "0x7A", "device": "OLED CH1116" },
            { "addr": "0x70", "device": "AHT20" }
          ],
          "reserved": false,
          "reason": null,
          "notes": "板载器件与外部 I2C 排针共用 PB6/PB7；I2C2 未引出，PB10/PB11 为 USART3/BLE（board_f103c8.h:39–42）"
        }
      ]
    },
    "adc": {
      "kind": "adc",
      "enum_type": "board_adc_id_t",
      "enum_prefix": "BOARD_ADC_",
      "count_symbol": "BOARD_ADC_COUNT",
      "id_range": [0, 255],
      "mock_bound": {
        "file": "tests/host/pm_port_mock.h",
        "macro": "MOCK_ADC_CHANNELS",
        "counts": "channel"
      },
      "entries": [
        {
          "id": 0,
          "name": "BOARD_ADC_NTC",
          "kind": "adc",
          "peripheral": { "instance": "ADC1", "channel": "IN4" },
          "pins": [
            {
              "role": "adc_in",
              "port": "A",
              "pin": 4,
              "af": "ADC1_IN4",
              "external_pull": "none",
              "internal_pull_required": false
            }
          ],
          "reserved": false,
          "reason": null,
          "notes": "PA4，NTC 分压（10k，beta 3950）（board_f103c8.h:48–50）"
        },
        {
          "id": 1,
          "name": "BOARD_ADC_POT",
          "kind": "adc",
          "peripheral": { "instance": "ADC1", "channel": "IN5" },
          "pins": [
            {
              "role": "adc_in",
              "port": "A",
              "pin": 5,
              "af": "ADC1_IN5",
              "external_pull": "none",
              "internal_pull_required": false
            }
          ],
          "reserved": false,
          "reason": null,
          "notes": "PA5，电位器；与 SPI1_SCK 复用，用 SPI1 前先 pm_adc_deinit（board_f103c8.h:48–50、README.md:521）"
        }
      ]
    },
    "pwm": {
      "kind": "pwm",
      "enum_type": "board_pwm_id_t",
      "enum_prefix": "BOARD_PWM_",
      "count_symbol": "BOARD_PWM_COUNT",
      "id_range": [0, 255],
      "mock_bound": {
        "file": "tests/host/pm_port_mock.h",
        "macro": "MOCK_PWM_COUNT",
        "counts": "hw_id"
      },
      "entries": [
        {
          "id": 0,
          "name": "BOARD_PWM_MOTOR_A",
          "kind": "pwm",
          "peripheral": { "instance": "TIM2", "channel": "CH1" },
          "pins": [
            { "role": "pwm", "port": "A", "pin": 0, "af": "TIM2_CH1" }
          ],
          "timer_index": 2,
          "reserved": false,
          "reason": null,
          "notes": "PA0，DRV8833 A 路；与 MOTOR_B 共享 TIM2 周期（board_f103c8.h:57–62）"
        },
        {
          "id": 1,
          "name": "BOARD_PWM_MOTOR_B",
          "kind": "pwm",
          "peripheral": { "instance": "TIM2", "channel": "CH2" },
          "pins": [
            { "role": "pwm", "port": "A", "pin": 1, "af": "TIM2_CH2" }
          ],
          "timer_index": 2,
          "reserved": false,
          "reason": null,
          "notes": "PA1，DRV8833 B 路；与 MOTOR_A 共享 TIM2 周期（board_f103c8.h:57–62）"
        },
        {
          "id": 2,
          "name": "BOARD_PWM_SERVO",
          "kind": "pwm",
          "peripheral": { "instance": "TIM4", "channel": "CH3" },
          "pins": [
            { "role": "pwm", "port": "B", "pin": 8, "af": "TIM4_CH3" }
          ],
          "timer_index": 4,
          "reserved": false,
          "reason": null,
          "notes": "PB8，舵机；PB9 无 PWM 通道，蜂鸣器走 TIM3 软件音调（board_f103c8.h:57–62）"
        }
      ]
    },
    "timer": {
      "kind": "timer",
      "enum_type": "board_timer_id_t",
      "enum_prefix": "BOARD_TIM_",
      "count_symbol": null,
      "id_range": [2, 4],
      "port_index_base": 2,
      "port_index_count": 3,
      "entries": [
        {
          "id": 2,
          "name": "BOARD_TIM_2",
          "kind": "timer",
          "peripheral": { "instance": "TIM2" },
          "pins": [],
          "reserved": false,
          "reason": null,
          "notes": "值即定时器号；PA0/PA1 无 TIM2 重映射，自由运行计数与电机 PWM 不能共存（board_f103c8.h:70–74）"
        },
        {
          "id": 3,
          "name": "BOARD_TIM_3",
          "kind": "timer",
          "peripheral": { "instance": "TIM3" },
          "pins": [],
          "reserved": false,
          "reason": null,
          "notes": "值即定时器号；被软件音调使用（board_f103c8.h:75–79）"
        },
        {
          "id": 4,
          "name": "BOARD_TIM_4",
          "kind": "timer",
          "peripheral": { "instance": "TIM4" },
          "pins": [],
          "reserved": false,
          "reason": null,
          "notes": "值即定时器号；被舵机使用（board_f103c8.h:75–79）"
        }
      ]
    },
    "tone": {
      "kind": "tone",
      "enum_type": "board_tone_id_t",
      "enum_prefix": "BOARD_TONE_",
      "count_symbol": "BOARD_TONE_COUNT",
      "id_range": [0, 255],
      "mock_bound": {
        "file": "tests/host/pm_port_mock.h",
        "macro": "MOCK_TONE_COUNT",
        "counts": "hw_id"
      },
      "entries": [
        {
          "id": 0,
          "name": "BOARD_TONE_BUZZER",
          "kind": "tone",
          "peripheral": { "instance": "TIM3" },
          "pins": [
            { "role": "tone", "port": "B", "pin": 9, "af": null }
          ],
          "timer_index": 3,
          "reserved": false,
          "reason": null,
          "notes": "PB9 只做软件音调，无 PWM 通道；若以后加回 PWM，两后端按引脚互斥（board_f103c8.h:81–83）"
        }
      ]
    },
    "track": {
      "kind": "track",
      "enum_type": "board_track_id_t",
      "enum_prefix": "BOARD_TRACK_",
      "count_symbol": "BOARD_TRACK_COUNT",
      "id_range": [0, 255],
      "mock_bound": {
        "file": "tests/host/pm_port_mock.h",
        "macro": "MOCK_TRACK_COUNT",
        "counts": "hw_id"
      },
      "entries": [
        {
          "id": 0,
          "name": "BOARD_TRACK_LEFT",
          "kind": "track",
          "peripheral": null,
          "pins": [
            {
              "role": "track",
              "port": "B",
              "pin": 14,
              "af": "SPI2_MISO",
              "external_pull": "unknown",
              "internal_pull_required": true
            }
          ],
          "spi_hw_id": 1,
          "reserved": false,
          "reason": null,
          "notes": "PB14，内部上拉；与 SPI2_MISO 互斥（board_f103c8.h:89–92、docs/00-contract.md:983–987）"
        }
      ]
    },
    "encoder": {
      "kind": "encoder",
      "enum_type": "board_encoder_id_t",
      "enum_prefix": "BOARD_ENCODER_",
      "count_symbol": "BOARD_ENCODER_COUNT",
      "id_range": [0, 255],
      "mock_bound": {
        "file": "tests/host/pm_port_mock.h",
        "macro": "MOCK_ENCODER_COUNT",
        "counts": "hw_id"
      },
      "entries": [
        {
          "id": 0,
          "name": "BOARD_ENCODER_LEFT",
          "kind": "encoder",
          "peripheral": null,
          "pins": [
            {
              "role": "encoder_a",
              "port": "A",
              "pin": 8,
              "af": null,
              "external_pull": "unknown",
              "internal_pull_required": true
            },
            {
              "role": "encoder_b",
              "port": "A",
              "pin": 9,
              "af": null,
              "external_pull": "unknown",
              "internal_pull_required": true
            }
          ],
          "irqn": "EXTI9_5_IRQn",
          "button": {
            "role": "encoder_button",
            "port": "B",
            "pin": 15,
            "af": "SPI2_MOSI",
            "external_pull": "none",
            "internal_pull_required": true
          },
          "reserved": false,
          "reason": null,
          "notes": "PA8=A、PA9=B、PB15=按键；PB15 与 SPI2_MOSI 互斥（board_f103c8.h:96–104、docs/00-contract.md:1033–1040）"
        }
      ]
    }
  },
  "constraints": [
    {
      "id": "tim2-counter-vs-pwm",
      "kind": "timer_role_exclusion",
      "members": ["timer:2", "pwm:BOARD_PWM_MOTOR_A", "pwm:BOARD_PWM_MOTOR_B"],
      "rule": "counter_excludes_output",
      "reason": "PA0/PA1 无 TIM2 重映射；自由运行计数与 PWM 改同一 ARR（board_f103c8.h:70–74、docs/00-contract.md:1081–1088）"
    }
  ]
}
```

### 3.10 与现有 C 表的逐项对应检查表

| JSON 路径 | C 现值 | 说明 |
| --- | --- | --- |
| `families.gpio.entries[0..4]` | `board_f103c8.c:9–15` | 5 条，顺序与 id 一致 |
| `families.uart.entries[0..2]` | `board_f103c8.h:21–24` + `pm_port_stm32f1.c:218–233` | 枚举只有 `BOARD_UART_DEBUG=1`、`COUNT=3`；0/2 为匿名记录 |
| `families.spi.entries[0..1]` | `board_f103c8.c:22–25` | SCK/MISO/MOSI 顺序 |
| `families.i2c.entries[0]` | `board_f103c8.c:32–34` | SCL/SDA |
| `families.adc.entries[0..1]` | `board_f103c8.c:41–44` | `ADC_CHANNEL_4` / `ADC_CHANNEL_5` 由 `IN4/IN5` 渲染 |
| `families.pwm.entries[0..2]` | `board_f103c8.c:52–59` | `timer_index` 2/2/4 |
| `families.timer.entries[0..2]` | `board_f103c8.h:75–79` | 值即定时器号，无 `COUNT` |
| `families.tone.entries[0]` | `board_f103c8.c:67–69` | PB9 + TIM3 |
| `families.track.entries[0]` | `board_f103c8.c:77–79` | `spi_hw_id = BOARD_SPI_2`（1） |
| `families.encoder.entries[0]` | `board_f103c8.c:90–93` | PA8/PA9 + `EXTI9_5_IRQn` + PB15 |

---

## 四、生成器流程

### 4.1 命令行接口

```text
python3 tools/boardgen.py --report [--input PATH] [--root PATH]
python3 tools/boardgen.py --write   [--input PATH] [--out-dir PATH] [--lock PATH]
python3 tools/boardgen.py --check   [--input PATH] [--lock PATH]
python3 tools/boardgen.py --version
```

| 选项 | 默认 | 说明 |
| --- | --- | --- |
| `--root` | 当前目录 | 工程根；用于解析相对路径与读取 `tests/host/pm_port_mock.h` |
| `--input` | `platform/stm32f103/board.json` | 输入文件 |
| `--out-dir` | `platform/stm32f103` | `--write` 的输出目录 |
| `--lock` | `tools/BOARDGEN.lock` | `--check` / `--write` 使用的锁文件 |
| `--report` | — | 只读：打印资源占用、ID 表、冲突报告，**不写文件** |
| `--write` | — | 生成并原子写入两个输出文件，然后更新锁文件 |
| `--check` | — | 只校验：不写文件；失败返回非零 |
| `--version` | — | 打印 `GENERATOR_VERSION` 与 `boardgen.py` 的 SHA-256 |

`--report` 与 `--write` / `--check` 互斥；同时给出返回用法错误（退出码 3）。

### 4.2 七个阶段

| 阶段 | 输入 | 动作 | 失败处理 | 退出码 |
| --- | --- | --- | --- | --- |
| 1. 解析 | 命令行、`board.json` | 读取 UTF-8（允许带 BOM，读入后去掉）；用 `object_pairs_hook` 拒绝重复键；拒绝 `NaN/Infinity` | 打印 `board.json:<行>:<列>` 与原因 | 1（数据） / 3（IO、用法） |
| 2. 规范化 | 解析后的对象 | 键排序仅用于哈希；记录按 `id` 升序；引脚按 3.8 的规范顺序；所有整数拒绝浮点；字符串去掉首尾空白后不得为空（`reason` 除外按条件） | 报规范化错误，不进入求解 | 1 |
| 3. 校验 | 规范化对象 + `pm_port_mock.h` | 执行第五节 V01–V20；**收集全部错误后一次性输出**，不在第一条停止 | 逐条打印 `规则号 + JSON 路径 + 期望/实际` | 1 |
| 4. 求解 | 校验通过的对象 | 只做枚举与冲突报告：计算 `COUNT`、检查 ID 连续性、构建引脚占用矩阵、TIM 角色矩阵、DMA 通道矩阵；**不做回溯、不做重编号、不做自动换脚** | 冲突为 ERROR 时停止渲染；WARN/INFO 继续 | 1 |
| 5. 渲染 | 求解后的 IR | 用内嵌模板渲染两个文件；禁止时间戳、随机数、`dict` 迭代顺序、平台路径分隔符 | 模板缺字段视为内部错误 | 3 |
| 6. 输出 | 渲染结果 | `--write`：写临时文件 → `fsync` → `os.replace()` 原子替换；`--check`：在内存/临时目录比较，不触碰工作树 | 写失败打印目标路径与 `errno` | 3 |
| 7. 锁 | 输入、生成器、输出 | `--write` 重算三类哈希并重写 `BOARDGEN.lock`；`--check` 按第七节顺序比对 | 漂移打印期望/实际哈希与首个差异行 | 2 |

### 4.3 规范化规则（决定哈希与 diff 的唯一口径）

1. **编码**：UTF-8，无 BOM；`board.json` 允许带 BOM 读入，但规范化字节不带 BOM。
2. **换行**：一律 LF。仓库已用 `.gitattributes:2` 强制 `* text=auto eol=lf`，生成器仍要显式写 `\n`，不依赖平台默认。
3. **键序**：`json.dumps(..., sort_keys=True, ensure_ascii=False, separators=(",", ":"))` 后追加一个 `\n`，作为 `input-sha256` 的输入字节。数组顺序不排序（记录顺序由 `id` 校验保证唯一）。
4. **整数**：只接受 `int`，不接受 `bool`（Python 的 `bool` 是 `int` 子类，需显式排除）；不接受 `1.0`、`"1"`。
5. **字符串**：NFC 归一化（`unicodedata.normalize("NFC", s)`），避免同一中文注释在 macOS/Windows 上产生不同字节。
6. **输出**：行尾 LF、文件末尾一个换行、无尾随空格；文件权限 `0644`（不写可执行位）。

### 4.4 退出码

| 码 | 含义 | 典型场景 |
| --- | --- | --- |
| `0` | 成功 | `--report` 完成；`--write` 完成；`--check` 无漂移 |
| `1` | 数据/校验失败 | schema 错、ID 冲突、必填字段缺失、mock 上界不足、静态约束冲突 |
| `2` | 漂移 | `--check` 时生成器哈希、输入哈希或任一输出字节与锁/工作树不一致 |
| `3` | 用法 / IO / 内部错误 | 参数组合非法、文件不存在、无写权限、模板缺字段 |

CI 只需判断 `!= 0`；本地可按码区分「改数据」与「改生成器」。

### 4.5 确定性要求

- 生成器**不得**读取系统时间、环境变量（除 `TZ` 无关的 `LANG` 也不读取）、当前用户名、绝对路径；
- 输出中的路径一律用相对工程根的 `/` 分隔形式；
- 所有集合遍历前排序；禁止用 `set` 直接渲染；
- 同一 Python 小版本下，`--write` 连续两次的 `sha256sum` 必须相同；M1 的验收就是这条。

---

## 五、校验规则清单

> 每条规则的错误信息必须包含：**规则号**、**JSON 路径**（如 `families.uart.entries[2].reason`）、**期望值**、**实际值**、**修复建议**。CI 日志不打印整份 JSON。

### 5.1 ID 与枚举

| 号 | 规则 | 判定方式 | 错误信息必须包含 |
| --- | --- | --- | --- |
| V01 | schema 版本 | `schema == "pm-board/1"` | 实际值；支持的版本列表 |
| V02 | 族/kind 合法 | 族键在允许集合内；`entries[i].kind == 族键` | 路径、允许集合、实际值 |
| V03 | id 类型与范围 | `type(id) is int` 且 `id_range[0] <= id <= id_range[1]` | 路径、闭区间、实际值 |
| V04 | 族内 id 唯一 | 同一族内 `id` 不得重复 | 重复 id、两条记录的 `name` |
| V05 | 族内 id 连续 | `0..max(id)` 每个整数恰好一条记录；TIM 为 `2..max(id)` | 缺失的 id 列表；若是有意空洞，提示「补一条 `name: null, reserved: true, reason: ...` 的匿名记录」 |
| V06 | `COUNT = max(id)+1` | 仅当 `count_symbol != null`：`COUNT == max(id)+1` | 计算值、声明值、`max(id)` |
| V07 | 枚举名唯一且合法 | 全局 `name` 不重复；`^[A-Za-z_][A-Za-z0-9_]*$`；以 `enum_prefix` 开头；不以 `pm_` 开头 | 冲突的两个路径；非法字符位置 |
| V08 | 匿名记录安全 | `name == null` 时必须 `reserved == true` 且 `reason` 非空 | 路径；缺失的 `reserved/reason` |
| V09 | 必填键完整 | `id/name/kind/peripheral/pins/reserved/reason` 必须出现；不得用缺省代替 | 缺失键名；引用契约 §22.2（`docs/00-contract.md:1282–1287`） |
| V10 | 未知键 | 出现未在 schema 声明的键且不以 `x_` 开头 | 键名、所在路径 |

### 5.2 UART / TIM 特例

| 号 | 规则 | 判定方式 | 错误信息必须包含 |
| --- | --- | --- | --- |
| V11 | UART 空洞合法 | UART 允许 `name: null`；`BOARD_UART_COUNT == max(id)+1`；至多一条 `usage == "debug"` | 若 `COUNT` 被改成 2 或 debug 不唯一，指出「现有契约是 USART1=0 留空、DEBUG=1、COUNT=3」并引用 `board_f103c8.h:20–24` |
| V12 | TIM 无 COUNT | `count_symbol` 必须为 `null`；生成器不得输出 `BOARD_TIM_COUNT` | 若发现 `BOARD_TIM_COUNT`，报「TIM 值即定时器号，现有头文件无 COUNT（board_f103c8.h:75–79）」 |
| V13 | TIM 值即定时器号 | 每条 TIM 的 `id` 等于 `peripheral.instance` 的编号（`TIM2→2`）；`entries` 为 `port_index_base..port_index_base+port_index_count-1` 的连续集合 | 实际 id、实例名、port 索引区间（`pm_port_stm32f1.c:1462–1464`） |
| V14 | timer_index 引用 | 每个 PWM/TONE 的 `timer_index` 必须命中一个 TIM 记录的 `id`，且落在 `[port_index_base, port_index_base+port_index_count)` | 路径、引用的值、可用 TIM id 列表 |

### 5.3 引脚、复用与资源

| 号 | 规则 | 判定方式 | 错误信息必须包含 |
| --- | --- | --- | --- |
| V15 | 引脚语法 | `port` 在 `A..D`；`pin` 在 `0..15`；同一记录内 `(port,pin)` 不重复 | 路径、非法坐标 |
| V16 | 引脚重叠诊断 | 构建 `(port,pin) → [记录]` 矩阵；同一坐标被多条记录声明时输出冲突报告 | 坐标、所有占用方（族+名字+行号）、建议（`exclusive` / `shared-by-design`）。本板的已知共享见 5.4 |
| V17 | AF 冲突 | 同一 `(port,pin)` 上不同记录的 `af` 非空且不相等时，报告 `AF_MISMATCH` | 坐标、两个 AF 值、两条记录 |
| V18 | 同族重复占用 | 同一族内两条非 reserved 记录声明同一 `(port,pin)` → ERROR | 坐标、两条记录；提示「一个物理引脚不能同时是两个逻辑 GPIO」 |
| V19 | TIM 通道冲突 | 同一 `timer_index` 下 `channel` 不得重复；同一 `timer_index` 同时出现 PWM 与 TONE → ERROR；`constraints` 中 `counter_excludes_output` 的成员同时出现 → ERROR | 定时器号、通道、两条记录；引用契约 §20.3（`docs/00-contract.md:1110–1127`） |
| V20 | 共享周期提示 | 同一 `timer_index` 有多个 PWM 且通道不同 → 不报错，输出 INFO「运行期必须同频」 | 定时器号、通道列表；引用契约 §14.1（`docs/00-contract.md:710–712`） |
| V21 | NSS 不可用 | `spi.hardware_nss.available == false` 时，任何记录声明 `nss: "hard"` 或请求硬件 NSS → ERROR | `available/reason/occupied_by`；引用 `README.md:823` |
| V22 | DMA 通道唯一 | 所有 `dma.rx/tx` 字符串不得重复；只允许 `DMA1_ChannelN` 形式；未登记 DMA 的外设不得推断通道 | 重复的通道号、两条记录；未知通道报「无可信数据，不推断」 |
| V23 | 引用完整性 | `spi_hw_id` 命中 SPI id；`attached.addr` 为 `0x` 开头的 7 位地址；`irqn` 为安全标识符 | 路径、引用值、可用 id |
| V24 | mock 上界 | 对每个有 `mock_bound` 的族：`used_max = max(非 reserved 记录的 id)`；按 `counts` 选择比较对象：`pin_id` → `MOCK_GPIO_COUNT`，`hw_id` → `MOCK_*_COUNT`，`channel` → `MOCK_ADC_CHANNELS`；要求 `macro >= used_max + 1` | 族、`used_max`、所需上界、宏名与当前值（`tests/host/pm_port_mock.h:9–21`） |
| V25 | 未知资源 | `pins == null` 时该记录必须是 `reserved: true` 且 `reason` 非空；报告 `UNKNOWN_OCCUPANCY`；任何依赖其引脚的表渲染失败 | 记录路径；「未知不是空闲，不能生成表」 |
| V26 | 安全字段无默认 | 输入类引脚必须显式给出 `external_pull`；`internal_pull_required` 必须显式；`reserved` 必须显式 | 缺失字段路径；引用契约 §22.2 |

### 5.4 本板当前的预期结果

| 检查 | 当前结果 | 说明 |
| --- | --- | --- |
| GPIO mock 上界 | **ERROR（M0 修复）** | `used_max=4`，需要 `MOCK_GPIO_COUNT >= 5`，当前为 4（`tests/host/pm_port_mock.h:9`）。M0 把 4 改为 5；只影响 mock 数组大小，不改变断言 |
| ADC mock 上界 | PASS | ADC 逻辑 ID 是**通道号**，比较对象是 `MOCK_ADC_CHANNELS=2`（`tests/host/pm_port_mock.h:14`），`used_max=1` 需要 2 |
| UART mock 上界 | PASS | `used_max=1`（id 2 是 reserved），需要 2，`MOCK_UART_COUNT=2`（`tests/host/pm_port_mock.h:10`） |
| PWM/TONE/TRACK/ENCODER/SPI/I2C | PASS | 见 `tests/host/pm_port_mock.h:11–18` |
| PA9 共享 | WARN | `BOARD_UART_DEBUG` 用 PA2/PA3，不冲突；但 **USART1（id 0，reserved）用 PA9/PA10**，与 `BOARD_ENCODER_LEFT` 的 B=PA9 重叠。报告为 `SHARED_PIN`，并注明「USART1 当前无逻辑名、未使用；一旦启用 id 0，必须同时停编码器」 |
| PA5/PA6/PA7 | WARN | ADC_POT/GPIO LED 与 SPI1 的 SCK/MISO/MOSI 共享，属于 `board_f103c8.h:26–32` 的既有限制 |
| PB13/PB14/PB15 | WARN | KEY2/TRACK/ENCODER 按键与 SPI2 共享，属于 `board_f103c8.h:26–32`、`docs/00-contract.md:983–987`、`1033–1040` |
| PA4/PB12 | ERROR if hard NSS | NTC 占 PA4、KEY1 占 PB12，硬件 NSS 不可用（`README.md:823`） |
| TIM2 同 timer_index | INFO | MOTOR_A/MOTOR_B 共享 TIM2 周期，运行期必须同频（`docs/00-contract.md:710–712`） |
| TIM2 counter | 约束命中才 ERROR | `constraints.tim2-counter-vs-pwm` 的成员同时启用时报告（`docs/00-contract.md:1081–1088`） |
| DMA 2/3/4/5 | PASS | SPI1/SPI2 各两条，互不重复（`pm_port_stm32f1.c:463–467`） |

> 说明：V16 的重叠**默认不是 ERROR**。本板的 SPI/ADC/GPIO/TRACK/ENCODER 共享是接线事实，运行期由各模块 `open` 时的互斥检查处理（`docs/00-contract.md:983–987`、`1033–1040`）。生成器只保证「看得见、可复现、带原因」，不替运行期做决定。

---

## 六、生成物形态

### 6.1 文件名与编译位置

| 文件 | 类型 | 编译方式 | 说明 |
| --- | --- | --- | --- |
| `platform/stm32f103/board_f103c8_ids.h` | 生成、公共 | 被 `board_f103c8.h` include | 只含枚举与 `COUNT`，无厂商类型 |
| `platform/stm32f103/board_f103c8.c` | 生成、端口内部 | `CMakeLists.txt:115–119` 的 `pm_port_stm32f1` 直接编译 | 全部 `static const` 表 + `pm_f1_*_ctx` 定义 |
| `platform/stm32f103/board_f103c8.h` | 人写、薄壳 | 被 APP 与 port include | 注释 + include，无第二套 ID |

不新增 `board_f103c8_pins.h`。表的消费方是 port，`pm_f1_*_ctx` 的 `extern` 已经在 `src/port/stm32f1/pm_port_stm32f1.h:23–24、42、58、72、90、105、121、142`，不需要再暴露一个公共头。

### 6.2 命名空间与可见性

| 名字 | 可见性 | 规则 |
| --- | --- | --- |
| `BOARD_GPIO_* / BOARD_UART_* / ...` | 公共（APP 可见） | 必须以 `BOARD_` 开头；禁止 `pm_` 前缀；生成器校验 V07 |
| `board_gpio_id_t` 等枚举类型 | 公共 | 名字由 `families.*.enum_type` 给定；不得改 |
| `s_gpio_map / s_spi_pins / ...` | 文件内 | `static const`，不导出符号 |
| `pm_f1_gpio_ctx / pm_f1_uart_ctx / ...` | 端口内 | 名字是 port 既有 ABI，生成器只提供定义；不得改名 |
| `pm_f1_uart_pins_t / pm_f1_uart_ctx_t` | 端口内 | M2 在 `pm_port_stm32f1.h` 新增，见 6.6 |

> `pm_f1_*` 不是 `pm_*` 公共 API；它是 port 内部接缝，已由 `pm_port_stm32f1.h` 声明，属于生成物必须匹配的既有约定。

### 6.3 `board_f103c8_ids.h` 完整形态

```c
/*
 * AUTO-GENERATED FILE - DO NOT EDIT.
 * generator: tools/boardgen.py 0.1.0
 * input: platform/stm32f103/board.json
 * input-sha256: <64 位小写十六进制>
 * regenerate: python3 tools/boardgen.py --write
 */
#ifndef BOARD_F103C8_IDS_H
#define BOARD_F103C8_IDS_H

/* Logical GPIO ids. */
typedef enum {
    BOARD_GPIO_LED_BLUE  = 0,   /* PA6 */
    BOARD_GPIO_LED_GREEN = 1,   /* PA7 */
    BOARD_GPIO_LED_RED   = 2,   /* PB0 */
    BOARD_GPIO_KEY1      = 3,   /* PB12, external 10k pull-up */
    BOARD_GPIO_KEY2      = 4,   /* PB13, no external pull-up */
    BOARD_GPIO_COUNT     = 5
} board_gpio_id_t;

/* Logical UART ids. USART1=0 is an intentional hole. */
typedef enum {
    BOARD_UART_DEBUG = 1,       /* USART2 on PA2/PA3 */
    BOARD_UART_COUNT = 3
} board_uart_id_t;

typedef enum {
    BOARD_SPI_1     = 0,        /* PA5 SCK, PA6 MISO, PA7 MOSI */
    BOARD_SPI_2     = 1,        /* PB13 SCK, PB14 MISO, PB15 MOSI */
    BOARD_SPI_COUNT = 2
} board_spi_id_t;

typedef enum {
    BOARD_I2C_1     = 0,        /* PB6 SCL, PB7 SDA */
    BOARD_I2C_COUNT = 1
} board_i2c_id_t;

typedef enum {
    BOARD_ADC_NTC   = 0,        /* PA4, ADC1_IN4 */
    BOARD_ADC_POT   = 1,        /* PA5, ADC1_IN5 */
    BOARD_ADC_COUNT = 2
} board_adc_id_t;

typedef enum {
    BOARD_PWM_MOTOR_A = 0,      /* PA0, TIM2_CH1 */
    BOARD_PWM_MOTOR_B = 1,      /* PA1, TIM2_CH2 */
    BOARD_PWM_SERVO   = 2,      /* PB8, TIM4_CH3 */
    BOARD_PWM_COUNT   = 3
} board_pwm_id_t;

/* The value IS the timer number; no COUNT symbol. */
typedef enum {
    BOARD_TIM_2 = 2,
    BOARD_TIM_3 = 3,
    BOARD_TIM_4 = 4
} board_timer_id_t;

typedef enum {
    BOARD_TONE_BUZZER = 0,      /* PB9 via TIM3 update interrupt */
    BOARD_TONE_COUNT  = 1
} board_tone_id_t;

typedef enum {
    BOARD_TRACK_LEFT = 0,       /* PB14, internal pull-up */
    BOARD_TRACK_COUNT = 1
} board_track_id_t;

typedef enum {
    BOARD_ENCODER_LEFT = 0,     /* PA8=A, PA9=B, PB15=button */
    BOARD_ENCODER_COUNT = 1
} board_encoder_id_t;

#endif /* BOARD_F103C8_IDS_H */
```

要点：

- 每个枚举值都**显式写出**，不依赖自增；生成器不重编号。
- UART 的 0/2 没有枚举名，但 `COUNT=3` 覆盖它们；这是裁决 3 要求保留的显式空洞。
- TIM 没有 `BOARD_TIM_COUNT`，与 `board_f103c8.h:75–79` 完全一致。
- 尾部注释由 `pins`/`notes` 生成；注释里不写数字 ID，避免与生成值漂移。

### 6.4 `board_f103c8.c` 的表结构

```c
#include "board_f103c8.h"
#include "pm_port_stm32f1.h"

static const pm_f1_gpio_map_t s_gpio_map[BOARD_GPIO_COUNT] = {
    [BOARD_GPIO_LED_BLUE]  = { GPIOA, GPIO_PIN_6 },
    [BOARD_GPIO_LED_GREEN] = { GPIOA, GPIO_PIN_7 },
    [BOARD_GPIO_LED_RED]   = { GPIOB, GPIO_PIN_0 },
    [BOARD_GPIO_KEY1]      = { GPIOB, GPIO_PIN_12 },
    [BOARD_GPIO_KEY2]      = { GPIOB, GPIO_PIN_13 },
};
_Static_assert((sizeof(s_gpio_map) / sizeof(s_gpio_map[0])) == BOARD_GPIO_COUNT,
               "s_gpio_map must match BOARD_GPIO_COUNT");

const pm_f1_gpio_ctx_t pm_f1_gpio_ctx = {
    .map   = s_gpio_map,
    .count = (uint16_t)BOARD_GPIO_COUNT,
};

/* UART: ids 0 and 2 are reserved but still have known pins. */
static const pm_f1_uart_pins_t s_uart_pins[BOARD_UART_COUNT] = {
    [0]                   = { GPIOA, GPIO_PIN_9,  GPIOA, GPIO_PIN_10 },
    [BOARD_UART_DEBUG]    = { GPIOA, GPIO_PIN_2,  GPIOA, GPIO_PIN_3  },
    [2]                   = { GPIOB, GPIO_PIN_10, GPIOB, GPIO_PIN_11 },
};
_Static_assert((sizeof(s_uart_pins) / sizeof(s_uart_pins[0])) == BOARD_UART_COUNT,
               "s_uart_pins must match BOARD_UART_COUNT");

const pm_f1_uart_ctx_t pm_f1_uart_ctx = {
    .pins  = s_uart_pins,
    .count = (uint8_t)BOARD_UART_COUNT,
};

static const pm_f1_pwm_pins_t s_pwm_pins[BOARD_PWM_COUNT] = {
    [BOARD_PWM_MOTOR_A] = { GPIOA, GPIO_PIN_0, TIM2, TIM_CHANNEL_1, 2u },
    [BOARD_PWM_MOTOR_B] = { GPIOA, GPIO_PIN_1, TIM2, TIM_CHANNEL_2, 2u },
    [BOARD_PWM_SERVO]   = { GPIOB, GPIO_PIN_8, TIM4, TIM_CHANNEL_3, 4u },
};
_Static_assert((sizeof(s_pwm_pins) / sizeof(s_pwm_pins[0])) == BOARD_PWM_COUNT,
               "s_pwm_pins must match BOARD_PWM_COUNT");

const pm_f1_pwm_ctx_t pm_f1_pwm_ctx = {
    .pins  = s_pwm_pins,
    .count = (uint8_t)BOARD_PWM_COUNT,
};

/* ... SPI / I2C / ADC / TONE / TRACK / ENCODER 同构 ... */

static const pm_f1_encoder_pins_t s_encoder_pins[BOARD_ENCODER_COUNT] = {
    [BOARD_ENCODER_LEFT] = { GPIOA, GPIO_PIN_8, GPIOA, GPIO_PIN_9,
                             EXTI9_5_IRQn, GPIOB, GPIO_PIN_15 },
};
_Static_assert((sizeof(s_encoder_pins) / sizeof(s_encoder_pins[0])) == BOARD_ENCODER_COUNT,
               "s_encoder_pins must match BOARD_ENCODER_COUNT");

const pm_f1_encoder_ctx_t pm_f1_encoder_ctx = {
    .pins  = s_encoder_pins,
    .count = (uint8_t)BOARD_ENCODER_COUNT,
};
```

- **C11 要求**：`_Static_assert` 是 C11 语法。`CMakeLists.txt:11` 当前是 `C99`，M2 改为 `C11`；`tests/host/CMakeLists.txt:5` 已经是 C11。若团队拒绝改标准，替代方案是仓库已有的 `PM_STATIC_ASSERT`（`include/pm/pm_common.h:17–19`），但本方案按裁决要求使用 `_Static_assert`。
- **所有表都是 `static const`**，不产生可写全局变量；`pm_f1_*_ctx` 是唯一的外部链接对象，且与既有 `extern` 一一对应。
- **数组长度用 `BOARD_*_COUNT`**，`_Static_assert` 再兜一层；生成器不会输出「裸数字长度」。
- **指定初始化器**绑定 ID 与行，避免顺序变化导致错位；UART 用显式下标 `[0]/[BOARD_UART_DEBUG]/[2]`。
- **通道名映射**固定为 `CH1..CH4 → TIM_CHANNEL_1..4`、`IN0..IN15 → ADC_CHANNEL_0..15`；映射表写在生成器里，`board.json` 只写语义名，不写 HAL 宏。

### 6.5 文件头注释

两个生成文件都以同一段头注释开头：

```
/*
 * AUTO-GENERATED FILE - DO NOT EDIT.
 * generator: tools/boardgen.py <GENERATOR_VERSION>
 * input: platform/stm32f103/board.json
 * input-sha256: <canonical JSON 的 SHA-256>
 * regenerate: python3 tools/boardgen.py --write
 */
```

- `generator` 版本是**人读标签**；`--check` 不以版本号判定，但版本出现在文件里，升版本必须重生成并更新输出哈希。
- `input-sha256` 让任意一份生成物都能反查它对应的输入；改 `board.json` 不重生成会在 CI 的 diff 中暴露。
- 禁止写入时间戳、主机名、绝对路径，否则确定性不成立。

### 6.6 `board_f103c8.h` 薄壳改造前后对比

**改造前**（`platform/stm32f103/board_f103c8.h:10–104`）：10 组枚举定义 + 注释，共 106 行。

**改造后**（骨架）：

```c
/*
 * board_f103c8.h - board description for the KEYSKING STM32F103C8T6 board.
 *
 * This is the ONLY file that has to change when the same library is moved to
 * another board. Pin numbers come from HARDWARE.md section 3.
 *
 * The id values themselves are generated from board.json; do not edit
 * board_f103c8_ids.h or board_f103c8.c by hand.
 */
#ifndef BOARD_F103C8_H
#define BOARD_F103C8_H

#include "board_f103c8_ids.h"

/* 语义注释保留在这里（不写数字 ID）：
 * - SPI1 = PA5 SCK / PA6 MISO / PA7 MOSI，与电位器、蓝/绿 LED 复用；
 * - SPI2 = PB13 SCK / PB14 MISO / PB15 MOSI，与 KEY2、循迹、编码器按键复用；
 * - I2C1 = PB6 SCL / PB7 SDA，OLED(0x7A)/AHT20(0x70) 与外部排针共用；
 * - ADC1_IN4=PA4(NTC)、ADC1_IN5=PA5(电位器，与 SPI1_SCK 复用)；
 * - TIM2 CH1/CH2=PA0/PA1 电机；TIM4 CH3=PB8 舵机；PB9 只做 TIM3 软件音调；
 * - PB14 循迹与 SPI2_MISO 互斥；PB15 编码器按键与 SPI2_MOSI 互斥。
 */
#endif /* BOARD_F103C8_H */
```

| 原内容 | 原行号 | 去向 |
| --- | --- | --- |
| `board_gpio_id_t` | `board_f103c8.h:11–18` | `board_f103c8_ids.h` |
| `board_uart_id_t` | `board_f103c8.h:21–24` | `board_f103c8_ids.h` |
| `board_spi_id_t` | `board_f103c8.h:33–37` | `board_f103c8_ids.h` |
| `board_i2c_id_t` | `board_f103c8.h:43–46` | `board_f103c8_ids.h` |
| `board_adc_id_t` | `board_f103c8.h:51–55` | `board_f103c8_ids.h` |
| `board_pwm_id_t` | `board_f103c8.h:63–68` | `board_f103c8_ids.h` |
| `board_timer_id_t` | `board_f103c8.h:75–79` | `board_f103c8_ids.h` |
| `board_tone_id_t` | `board_f103c8.h:84–87` | `board_f103c8_ids.h` |
| `board_track_id_t` | `board_f103c8.h:91–94` | `board_f103c8_ids.h` |
| `board_encoder_id_t` | `board_f103c8.h:101–104` | `board_f103c8_ids.h` |
| 引脚/上下文表 | `board_f103c8.c:9–98` | `board_f103c8.c`（生成） |

**不并列两套 ID** 的验收方式：薄壳里不得再出现 `= 0`、`= 1` 这类枚举赋值；`grep -n 'BOARD_.*=' platform/stm32f103/board_f103c8.h` 必须为空（注释里的 `0x7A/0x70` 除外）。

### 6.7 UART 表的 port 侧改动（M2 专项）

在 `src/port/stm32f1/pm_port_stm32f1.h` 增加（放在 GPIO 结构之后）：

```c
typedef struct {
    GPIO_TypeDef *tx_port;
    uint16_t      tx_pin;
    GPIO_TypeDef *rx_port;
    uint16_t      rx_pin;
} pm_f1_uart_pins_t;

typedef struct {
    const pm_f1_uart_pins_t *pins;
    uint8_t                  count;
} pm_f1_uart_ctx_t;

extern const pm_f1_uart_ctx_t pm_f1_uart_ctx;
```

在 `src/port/stm32f1/pm_port_stm32f1.c`：

1. 把 `uart_gpio_init(uint8_t idx)` 的 `if/else` 三组引脚（`211–233`）替换为：

```c
static void uart_gpio_init(const pm_f1_uart_ctx_t *c, uint8_t idx)
{
    GPIO_InitTypeDef init;
    const pm_f1_uart_pins_t *p = &c->pins[idx];

    gpio_clk_enable(p->tx_port);
    gpio_clk_enable(p->rx_port);

    init.Speed = GPIO_SPEED_FREQ_HIGH;
    init.Pull  = GPIO_NOPULL;
    init.Pin   = p->tx_pin;
    init.Mode  = GPIO_MODE_AF_PP;
    HAL_GPIO_Init(p->tx_port, &init);

    /* RX: plain input with pull-up. AF_PP on STM32F1 keeps the output driver
     * active and blocks the peer's TX line (confirmed on hardware 2026-11-18,
     * pm_port_stm32f1.c:242–248). */
    init.Pull  = GPIO_PULLUP;
    init.Pin   = p->rx_pin;
    init.Mode  = GPIO_MODE_INPUT;
    HAL_GPIO_Init(p->rx_port, &init);
}
```

2. 在 `f1_uart_open()` 里，把 `PM_UNUSED(ctx)` 改成取表：`const pm_f1_uart_ctx_t *c = (const pm_f1_uart_ctx_t *)ctx;`；保留 `idx >= PM_F1_UART_COUNT` 检查，并补 `idx >= c->count` 的检查（返回 `PM_ERR_RANGE`）；调用改为 `uart_gpio_init(c, idx)`。
3. 在 port 文件加一条编译期绑定：

```c
PM_STATIC_ASSERT(BOARD_UART_COUNT == PM_F1_UART_COUNT,
                 board_uart_count_must_match_port);
```

4. 在 `s_port` 注册表把 `.uart_ctx = NULL` 改为 `.uart_ctx = (void *)&pm_f1_uart_ctx`（`pm_port_stm32f1.c:2722`）。

行为等价性：三组引脚与 `PM_F1_UART_COUNT=3`（`pm_port_stm32f1.c:182`）逐项一致；`s_uart[]` 的实例/IRQn 表（`193–197`）不动。M3 用 `BOARD_UART_DEBUG` 回显验证。

### 6.8 禁止手改

- 两个生成文件头部的 `DO NOT EDIT` 是硬约定；CI `--check` 会发现手改。
- 代码评审只看 `board.json`、`boardgen.py`、`board_f103c8.h` 与 `BOARDGEN.lock`；生成文件的 diff 应当能由输入 diff 解释。
- 回滚时整文件回滚，不做「只改一行生成物」的修补。

---

## 七、锁与漂移

### 7.1 `tools/BOARDGEN.lock` 格式

沿用 `tools/CHECKER.lock:1–7` 的 `key = value` 风格，便于人读与 grep：

```ini
# 板级生成器锁文件：改任何一项都等于声明「我重生了生成物」
lock-schema        = 1
version            = 0.1.0        # 仅供人读；--check 不比较此字段
generator          = tools/boardgen.py
generator-sha256   = <64 hex>
input              = platform/stm32f103/board.json
input-sha256       = <64 hex>
output-count       = 2
output-0.path      = platform/stm32f103/board_f103c8_ids.h
output-0.sha256    = <64 hex>
output-1.path      = platform/stm32f103/board_f103c8.c
output-1.sha256    = <64 hex>
```

- `version` 只是标签；升版本改它，不因它单独判失败。
- `lock-schema` 变化才允许字段结构变化；`--check` 遇到未知 `lock-schema` 返回 3。
- 不复用、不修改 `tools/CHECKER.lock`（`README.md:724–725` 明确该脚本判定规则不动；`tools/CHECKER.lock:13–15` 也说明本仓仍锁 3.3.1）。

### 7.2 哈希算法与规范化

| 对象 | 算法 | 输入字节 |
| --- | --- | --- |
| `generator-sha256` | SHA-256 | `tools/boardgen.py` 源码：UTF-8 解码、去 BOM、CRLF/CR→LF、NFC 归一化后重新编码 |
| `input-sha256` | SHA-256 | 4.3 定义的 canonical JSON：`sort_keys=True, ensure_ascii=False, separators=(",", ":")` + `"\n"`，UTF-8 无 BOM |
| `output-*.sha256` | SHA-256 | 生成文件的最终字节：LF、UTF-8 无 BOM、末尾一个换行 |

规范化只影响**哈希**，不改变写盘内容；写盘内容本身就是规范化后的字节。

### 7.3 `--check` 判定顺序

```text
1. 读取 BOARDGEN.lock；缺文件 / lock-schema 不支持        -> 退出 3
2. 计算当前 generator-sha256，与锁比较
   不一致 -> 打印 "generator changed: lock=..., actual=..."  -> 退出 2
3. 读取 board.json，按 4.3 规范化，计算 input-sha256
   不一致 -> 打印 "input changed: lock=..., actual=..."      -> 退出 2
4. 在内存/临时目录重生成两个输出
   任一输出与工作树文件字节不同
        -> 打印文件路径、首个差异字节偏移、期望哈希/实际哈希 -> 退出 2
5. 锁里声明的输出不存在，或工作树多出未声明的生成文件
        -> 打印缺失/多余路径                                  -> 退出 2
6. 全部一致 -> 打印 "boardgen: clean (input=..., outputs=2)"  -> 退出 0
```

关键点：

- **先比生成器再比输入**：生成器改了但输入没变，也要失败；这防止「生成器逻辑改了、忘了重生成」。
- **输出比较是逐字节**，不是语义比较；注释、空行、行尾都算。
- **不比较 `version`**；版本变化不单独导致失败，但版本嵌入输出头注释，重生成后输出哈希会变。
- `--check` **等价于**「在干净工作树执行 `--write` 后 `git diff --exit-code`」；实现上不落盘，避免 CI 修改工作树。若团队更愿意用字面命令，CI 也可以写成 `python3 tools/boardgen.py --write && git diff --exit-code -- platform/stm32f103 tools/BOARDGEN.lock`，两者判据相同。

### 7.4 CI 中的执行位置

| 作业 | 步骤位置 | 命令 | 失败判据 |
| --- | --- | --- | --- |
| `host-tests`（windows-latest） | checkout 之后、CMake 配置之前 | `python tools/boardgen.py --check` | 退出非 0；同时验证 Windows 检出的 CRLF 不会造成假漂移（`.gitattributes:2`） |
| `firmware`（ubuntu-latest） | checkout 之后、下载工具链之前 | `python3 tools/boardgen.py --check` | 退出非 0；早失败，省下工具链下载时间 |
| `layering`（ubuntu-latest） | checkout 之后、版本检查之前 | `python3 tools/boardgen.py --check` + 角色断言（见第八节） | 退出非 0，或角色断言失败 |

`--check` 在两个平台各跑一次，是为了证明「同一输入两次运行逐字节一致」不依赖操作系统；M1 的本地验收同样跑两次并比 `sha256sum`。

---

## 八、CI 与闸门

### 8.1 三条闸门与三个作业的对应关系

裁决 5 要求：分层检查、C 编译、Host Mock 在 M2（生成物首次入库）**同 PR 上线**。对应关系：

| 闸门 | 作业 | 具体命令 / 步骤 | 失败判据 |
| --- | --- | --- | --- |
| 分层检查 | `layering` | `python3 tools/check_layering.py . --roles .arch-roles` | 退出码 1（存在 ERROR），或角色断言失败 |
| C 编译 | `firmware` | `cmake --build build-arm` | 任一编译/链接错误；生成物语法错误、`_Static_assert` 失败都会在这里暴露 |
| Host Mock | `host-tests` | `ctest --test-dir build-host -C Release --output-on-failure` | 任一断言失败；新增 `test_board_ids.c` 编译失败也算 |
| 生成物漂移 | `host-tests` + `firmware` + `layering` | `python tools/boardgen.py --check` | 退出码 2（漂移）或 1（数据非法） |

### 8.2 `host-tests` 作业改动

在 `.github/workflows/ci.yml:13–24` 的 checkout 之后、CMake 配置之前插入：

```yaml
      - name: 生成物漂移（Windows）
        run: python tools/boardgen.py --check
```

在 `tests/host/CMakeLists.txt` 做两处改动：

1. `PM_TEST_SOURCES`（`tests/host/CMakeLists.txt:14–26`）加入 `test_board_ids.c`；
2. `target_include_directories`（`tests/host/CMakeLists.txt:43–46`）加入 `../../platform/stm32f103`。

新增 `tests/host/test_board_ids.c`（编译期断言，不依赖硬件）：

```c
#include "board_f103c8.h"

_Static_assert(BOARD_GPIO_LED_BLUE == 0, "GPIO id drift");
_Static_assert(BOARD_GPIO_KEY2 == 4, "GPIO id drift");
_Static_assert(BOARD_GPIO_COUNT == 5, "GPIO COUNT drift");
_Static_assert(BOARD_UART_DEBUG == 1, "UART debug id drift");
_Static_assert(BOARD_UART_COUNT == 3, "UART COUNT drift");
_Static_assert(BOARD_SPI_1 == 0 && BOARD_SPI_2 == 1, "SPI id drift");
_Static_assert(BOARD_ADC_NTC == 0 && BOARD_ADC_POT == 1, "ADC id drift");
_Static_assert(BOARD_PWM_MOTOR_A == 0 && BOARD_PWM_SERVO == 2, "PWM id drift");
_Static_assert(BOARD_TIM_2 == 2 && BOARD_TIM_3 == 3 && BOARD_TIM_4 == 4,
               "TIM value must equal timer number");
_Static_assert(BOARD_TONE_BUZZER == 0 && BOARD_TRACK_LEFT == 0 &&
               BOARD_ENCODER_LEFT == 0, "singleton id drift");

void board_ids_compile_check(void);
void board_ids_compile_check(void) { }
```

这条闸门的意义：生成物若把 `BOARD_UART_DEBUG` 重编号、把 `BOARD_TIM_2` 改成 0、或把 `COUNT` 算错，**主机侧编译就失败**，不需要等上板。

### 8.3 `firmware` 作业改动

在 `.github/workflows/ci.yml:26–49` 的 checkout 之后插入：

```yaml
      - name: 生成物漂移（Linux）
        run: python3 tools/boardgen.py --check
      - name: 生成物必须已入库
        run: |
          git ls-files --error-unmatch \
            platform/stm32f103/board_f103c8_ids.h \
            platform/stm32f103/board_f103c8.c
```

- 第二条防止生成物被 `.gitignore` 静默排除；如果它们没入库，`--check` 的比较对象就不存在。
- 现有构建（`cmake -S . -B build-arm ... && cmake --build build-arm`）会把生成的 `board_f103c8.c` 编进 `pm_port_stm32f1`（`CMakeLists.txt:115–119`），并编译薄壳与 ID 头；C 编译闸门不需要新增命令。
- M2 若采用 `_Static_assert`，同一 PR 把 `CMakeLists.txt:11` 的 `CMAKE_C_STANDARD` 从 99 改为 11；该作业会立即验证 HAL、port、demo 在 C11 下无警告。

### 8.4 `layering` 作业改动

在 `.github/workflows/ci.yml:51–61` 的 checkout 之后、版本检查之前插入：

```yaml
      - name: 生成物漂移（分层作业）
        run: python3 tools/boardgen.py --check
      - name: 生成物角色断言（必须是 bsp，且未被 ignore）
        run: |
          python3 - <<'PY'
          import importlib.util, sys
          spec = importlib.util.spec_from_file_location("cl", "tools/check_layering.py")
          cl = importlib.util.module_from_spec(spec)
          spec.loader.exec_module(cl)
          cfg = cl.load_roles(".", ".arch-roles")
          cl.set_ignores(cfg.ignores)
          bad = []
          for rel in ("platform/stm32f103/board_f103c8.c",
                      "platform/stm32f103/board_f103c8_ids.h"):
              if cl.is_ignored(rel):
                  bad.append(f"{rel}: 被 ignore 排除")
              elif cl.resolve_layer(rel, cfg) != "bsp":
                  bad.append(f"{rel}: 角色={cl.resolve_layer(rel, cfg)!r}，期望 'bsp'")
          if bad:
              print("\n".join(bad))
              sys.exit(1)
          print("board artifacts: bsp, scanned")
          PY
```

这条断言直接调用检查器自己的 `load_roles / is_ignored / resolve_layer`（`tools/check_layering.py:339–454`），**不修改检查器判定规则**，只验证「生成物确实进入扫描且被判为 bsp」。

### 8.5 分层检查如何覆盖生成物（避免被 `build/` 跳过）

1. `iter_c_files()` 只遍历 `.c/.h`，并跳过 `SKIP_DIRS` 与 `.arch-roles` 的 `ignore`（`tools/check_layering.py:457–480`）。
2. `platform/` 不在 `SKIP_DIRS`（`253–256`），生成物在 `platform/stm32f103/` 会被扫描。
3. `resolve_layer()` 先按规则匹配路径，`platform/stm32f103/board_*` 命中 `bsp`（`.arch-roles:40`、`tools/check_layering.py:426–432`）。
4. `bsp` 是深度 0，允许 include 厂商头与 HAL；生成的 `.c` 只 include `board_f103c8.h` 与 `pm_port_stm32f1.h`，不调用上层函数，不定义可写全局变量，因此不会新增 ERROR/WARN。
5. **但检查器对「未分层文件」只打 NOTE，不报 ERROR**（`tools/check_layering.py:1762–1766`）；只有「完全没有分层信息」或「角色清单没匹配到任何文件」才是 ERROR（`1741–1748`）。所以不能只依赖扫描：8.4 的角色断言是必要补充。
6. 若生成物放到 `build-gen/`：`.arch-roles:9` 的 `ignore = build-*/` 会让 `is_ignored()` 返回 true（`409–423`），扫描跳过；`.gitignore:2` 让 Git 不提交；`--check` 没有入库对象可比。三重失效，因此 2.4 的落点约束是硬约束。

### 8.6 M2 的合并顺序

同一个 PR 内按以下顺序落地，保证任何一次提交都能过闸门：

1. `board.json` + 生成器 + 生成物 + 薄壳 + `BOARDGEN.lock`；
2. `tests/host/test_board_ids.c` + `tests/host/CMakeLists.txt`；
3. `CMakeLists.txt` 的 C11；
4. port 的 UART 表消费（6.7）；
5. CI 三个作业的步骤。

不要把「生成物」与「port 消费」拆成两个 PR；否则中间态会出现 `pm_f1_uart_ctx` 未定义或未使用。

---

## 九、M0–M3 交付物与验收标准

### 9.1 M0：规范与数据

| 项 | 内容 |
| --- | --- |
| 交付物 | `platform/stm32f103/board.json`（3.9 全文）；`docs/03-boardgen.md`（schema、生成流程、锁、闸门）；`tests/host/pm_port_mock.h:9` 把 `MOCK_GPIO_COUNT` 从 `4u` 改为 `5u` |
| 验收方式 | ① `python3 -m json.tool board.json` 通过；② 按 3.10 的检查表逐项对照 `board_f103c8.h/.c`，10 个族、全部记录无遗漏；③ `cmake -S tests/host -B build-host && cmake --build ... && ctest ...` 仍全过；④ `python3 tools/check_layering.py . --roles .arch-roles` 仍为 0 ERROR / 20 WARN |
| 不通过处理 | 以现有 C 为准修 JSON；**不允许**为了迁就 JSON 改 C。若发现现有 C 本身有误，单独开 issue，不在 M0 顺手改 |

M0 的 `MOCK_GPIO_COUNT` 改动只扩大 mock 数组（`tests/host/pm_port_mock.c:45–46、988`），不改变任何断言；`test_main.c:1734` 用 `MOCK_GPIO_COUNT` 作为「未知引脚」，改后仍是未知。

### 9.2 M1：只读工具

| 项 | 内容 |
| --- | --- |
| 交付物 | `tools/boardgen.py` 的 `--report`、`--version`；冲突检测器；不含 `--write` 的渲染代码（或渲染代码不落盘） |
| 验收方式 | ① 同一输入连续两次 `--report`，输出 `sha256sum` 相同；② 报告包含全部记录、ID 表、引脚矩阵、TIM/DMA/NSS 冲突；③ 运行后 `git status --porcelain` 为空；④ 用 `/tmp` 下的坏输入（重复 id、缺 `reserved`、UART COUNT=2）验证退出码 1 与错误信息；⑤ 冲突报告逐条对照 5.4 的预期表 |
| 不通过处理 | 确定性失败：去掉所有集合无序遍历与时间戳；冲突不可复现：排序后输出，并固定报告格式。M1 不产出 C，不允许提前写 `platform/` |

M1 的闸门就是裁决 5 的「同一输入两次运行输出逐字节一致 + 冲突判定可复现」。

### 9.3 M2：生成物入库

| 项 | 内容 |
| --- | --- |
| 交付物 | `board_f103c8_ids.h`、生成的 `board_f103c8.c`、薄壳 `board_f103c8.h`、`tools/BOARDGEN.lock`、`tests/host/test_board_ids.c`、`tests/host/CMakeLists.txt` 改动、`CMakeLists.txt:11` C11、port UART 表消费（6.7）、CI 三作业步骤 |
| 验收方式 | ① `python3 tools/boardgen.py --write` 后 `git diff --exit-code` 为空；② `--check` 退出 0；③ `host-tests` / `firmware` / `layering` 三作业全绿；④ 固件构建 0 error、0 项目代码警告（`CMakeLists.txt:45–46`）；⑤ 记录 Flash/RAM 与 M2 前的差值（表驱动替换，预期只差 UART 表与 `_Static_assert` 的零运行时开销） |
| 不通过处理 | 整 PR 回滚；`board.json` 可保留（它是新增文件，不影响旧构建）。若只是格式化差异，修生成器模板后重生成，不手改生成物。若 C11 引起 HAL 警告，先确认是否既有告警；不允许为过关降级警告策略（`README.md:791–795`） |

M2 的「生成物首次入库」必须与三条闸门同 PR，依据裁决 5。

### 9.4 M3：上板验证

交付物：一份上板记录表，每个外设一行，包含「命令 / 原始回包 / 与 M2 前是否一致 / 结论」；UART 与 GPIO 必须留原始回包。

| 外设 | 验证动作 | 通过标准 | 证据记录 |
| --- | --- | --- | --- |
| GPIO | 依次翻转蓝/绿/红 LED；读 KEY1/KEY2 | LED 与逻辑 ID 一一对应；KEY1（外部上拉）与 KEY2（无外部上拉）都能读到稳定电平，不随机跳变 | 板端日志：`id/level` 行 |
| UART | `BOARD_UART_DEBUG` 115200 回显 | 收发字节一致；换板只改 `board.json` 后重新生成，仍一致 | 回显日志 + `--check` 哈希 |
| SPI | 主机初始化 + 短传输（无从机时看波形/计数） | 与 M2 前行为一致；不要求接从机（`README.md:65`） | 逻辑分析仪或板端计数 |
| I2C | 读 AHT20（0x70） | 触发写 + 等待 + 读的时序与 `README.md:105–108` 一致 | 板端读值 |
| ADC | 读 NTC/POT 原始值 | 通道号与 `BOARD_ADC_NTC/POT` 对应；PA5 使用前 SPI1 已释放；**不声称绝对精度/线性度**（`README.md:67`） | 原始值日志 |
| PWM/电机/舵机 | 复用板端已验收用例 | PWM/电机与 `README.md:197–198` 一致；舵机五档脉宽与 `README.md:75`（板端 §140）一致 | 板端回包 |
| TONE | 只做编译与命令回包回归 | 本仓 `pm_tone` 仍只到主机 mock（`README.md:69`）；板端 M5 的听感属于板端自有实现（`README.md:236–237`），**不作为本仓软件音调的上板证据** | 板端回包 |
| TRACK/ENCODER | 复用板端已验收用例 | 与 `README.md:199–200` 的记录逐条一致 | 板端回包 |

M3 的边界：v1 只对 **UART + GPIO** 做「新数据链路」的上板确认；其余外设是**回归确认**，不把既有验证深度抬高。README 的「不能做什么」表（`README.md:61–81`）仍是上限，M3 不得写成「全部已验证」。

不通过处理：若某外设行为与 M2 前不一致，先逐 token 对比生成表与 M2 前的旧表；若差异来自生成错误，回滚 M2 并修 `board.json` / 模板；若差异来自板端环境（接线、器件、供电），在记录中写明环境差异，不回改生成物。

---

## 十、风险与回滚

| 风险 | 表现 | 缓解 | 回滚 |
| --- | --- | --- | --- |
| 生成器确定性 | Windows 检出 CRLF、`dict` 顺序、`set` 遍历、时间戳导致同一输入两次输出不同 | 4.3 的规范化；`.gitattributes:2` 强制 LF；输出前排序；M1 用两次 `sha256sum` 验收；CI 在 Windows 与 Linux 各跑一次 `--check` | 修模板/排序后重生成；不手工修正输出 |
| 数据转录错误 | `board.json` 与 `board_f103c8.h/.c` 某条引脚/ID 不一致 | 3.10 的逐项检查表；M0 以 C 为准；生成物的 `_Static_assert` 与 `test_board_ids.c` 兜底；M2 前后对比 Flash/RAM 与符号 | 以旧 C 为基准修 JSON；若已入库，回滚 M2 提交，保留 JSON 修正后再重做 |
| 分层角色争议 | 生成物被当成 `glue` 或被 `build-*/` 跳过 | 文件名强制 `board_` 前缀（`.arch-roles:40` 先于 `:43`）；生成物固定 `platform/stm32f103/`；8.4 的角色断言；2.4 的反例说明 | 改名回 `board_*` 并移回 `platform/`；角色断言会立即失败，阻止合并 |
| 上游 `CHECKER.lock` 的哈希缺口 | `--version --lock` 只比对 `checker-version/source-commit/source-repo`（`tools/check_layering.py:1416–1428`），不校验 `source-blob` 或本地文件字节；本地改脚本只要常量不变就能过版本门禁 | **不要复用这个模式**：`BOARDGEN.lock` 直接哈希 `boardgen.py` 字节（7.2），生成器任何改动都会漂移；`CHECKER.lock` 保持不动（`README.md:724–725`、`tools/CHECKER.lock:13–15`） | 若发现检查器被本地改动，按 `README.md:761–772` 的升级流程重置；不在本方案范围内动它 |
| 薄壳化破坏对外接口 | APP 仍在用旧枚举名/`COUNT`，重命名或漏 include 导致编译失败 | 生成 ID 与旧名逐项一致（6.3）；`test_board_ids.c` 编译期断言；薄壳保留 `#include "board_f103c8_ids.h"`；APP 的 include 路径不变（`README.md:304–307`） | 回滚薄壳与生成 ID 头，恢复旧 `board_f103c8.h/.c`；`board.json` 可保留 |
| UART 表消费改变行为 | `uart_gpio_init()` 重构后 TX/RX 引脚接反或时钟未开 | 6.7 的引脚与旧 `if/else` 逐项一致；`PM_STATIC_ASSERT(BOARD_UART_COUNT == PM_F1_UART_COUNT)`；M3 用 `BOARD_UART_DEBUG` 回显验证 | 单独回滚 6.7 的 port 改动，保留 ID 生成；UART 表可暂时不消费，但生成物仍与 JSON 一致 |
| C11 改动 | HAL 或 port 在 C11 下出现新警告 | `CMakeLists.txt:45–46` 的警告策略不变；firmware 作业立即验证；只改标准，不改警告 | 把 `_Static_assert` 换成 `PM_STATIC_ASSERT`（`include/pm/pm_common.h:17–19`），`CMakeLists.txt:11` 恢复 C99 |
| `MOCK_GPIO_COUNT` 改动 | mock 数组变大，个别「越界」测试的边界值变化 | 只改 `tests/host/pm_port_mock.h:9` 的 4→5；`test_main.c:1734` 用宏本身作为未知值，语义不变；host-tests 全量回归 | 回滚该一行；若回滚，V24 会把 GPIO 报为 ERROR，需显式记录例外 |
| 锁文件假漂移 | 编辑器改 BOM/换行导致哈希变化 | 哈希前做 BOM 去除、CRLF→LF、NFC；`.gitattributes:2`；`--check` 打印首个差异字节偏移，便于定位 | 重新 `--write` 并提交锁；不要手改哈希 |
| 消费者被迫安装 Python | 误把生成器接进 `add_subdirectory` 构建 | 生成物入库；`CMakeLists.txt` 不调用 Python；`--check` 只在 CI/维护期运行（裁决 1） | 删除任何构建期 Python 调用；消费者只编译入库的 `.c/.h` |

**总回滚策略**：

1. M2 是单一可回滚提交：`git revert <M2>` 会同时恢复旧 `board_f103c8.h/.c`、删除生成物与锁、移除 CI 步骤。
2. `board.json` 是新增文件，回滚 M2 时可保留，供下一次重做；它不影响旧构建。
3. 任何情况下**不手改生成物**；修数据或修模板后重新 `--write`。

---

## 十一、与契约的关系

### 11.1 是否需要新增契约条款

需要。`board.json` 已经成为「ID 与引脚的逻辑真源」，而契约目前只规定 `board` 行属于 `bsp`（`docs/00-contract.md:74–75`），没有规定：

- 谁是板级数据的唯一真源；
- ID 首次分配权归谁、生成器能否重编号；
- 生成物入库与消费者不运行生成器的约束；
- 必填安全字段缺失时的失败语义；
- 生成物漂移的闸门。

这些都属于「上层可以依赖的行为」，应当写进 `docs/00-contract.md`，而不是只放在实施文档里。

### 11.2 建议新增 §27「板级数据与生成物」

位置：`docs/00-contract.md` 末尾，§26（`docs/00-contract.md:1478–1499`）之后。建议条款：

```
## 27. 板级数据与生成物（PM_AutoConfig）

### 27.1 单一真源
- platform/<chip>/board.json 是板级逻辑 ID、引脚、复用与保留资源的唯一逻辑真源。
- tools/boardgen.py 只做解析、校验、枚举与渲染；不生成 HAL 初始化、时钟树、ISR/NVIC，
  不替代 pm_timer_claim()，不做运行期分配与热插拔。
- 生成物提交入库；消费者构建不运行生成器、不需要 Python。

### 27.2 ID 分配
- ID 首次分配权归人：id/name/reserved/reason 由人在 board.json 中写明。
- 生成器只校验唯一性、COUNT = max(id)+1、UART 空洞与 TIM 值即定时器号，禁止重编号。
- UART 的 USART1=0 留空、BOARD_UART_DEBUG=1、BOARD_UART_COUNT=3 是显式契约；
  TIM 的 BOARD_TIM_2/3/4 取值为 2/3/4，且不生成 BOARD_TIM_COUNT。
- 新增/删除记录可以改变 COUNT；已有记录的 id 不得改变。

### 27.3 生成物边界
- 生成物位于 platform/<chip>/board_*.{h,c}，在 .arch-roles 中判为 bsp；
  文件名必须以 board_ 开头，禁止放到 build-*/ 等被 ignore 的目录。
- 公共部分只有 BOARD_ 前缀的 ID 枚举；引脚表为 static const，pm_f1_*_ctx 是端口接缝。
- 生成文件头必须标注生成器版本、输入哈希与「禁止手改」。

### 27.4 失败语义
- 必填安全字段（reserved、pins、reason、输入引脚的 external_pull）没有默认值；
  缺失即失败，不按 0/false/空闲处理。
- 未知资源用 pins: null 表达，必须 reserved=true 且 reason 非空；不得视为空闲。
- 本条款与 §22.2 的 UNSET 语义同构：没有决定就是错误，不是默认值。

### 27.5 漂移闸门
- tools/BOARDGEN.lock 锁定 board.json 规范化字节、生成器源码与每个输出的 SHA-256；
  版本号只作人读标签。
- CI 重生成后逐字节 diff，不为空即失败；分层检查、C 编译、Host Mock 在生成物首次入库
  的同一 PR 上线。
```

### 11.3 建议修改的既有条款

| 位置 | 修改 | 理由 |
| --- | --- | --- |
| `docs/00-contract.md:74–75`（§2 `board` 行之后） | 补一句：「`platform/*/board.json` 与生成物同属板级数据；生成器 `tools/boardgen.py` 是构建期工具，不属于四层。」 | 给 board.json 一个明确的归属，避免被误判成新层 |
| `docs/00-contract.md:905–909`（§16 版本与兼容） | 补一句：「生成物中的 ID 枚举值是源码兼容的一部分；生成器不得重编号，新增记录只能追加新 id。」 | 现在只说了结构体布局不承诺 ABI，没覆盖 ID 稳定性 |
| `docs/01-layering.md:59–64`（§1 目录树） | 加入 `board.json`、`board_f103c8_ids.h`、`tools/boardgen.py`、`tools/BOARDGEN.lock` | 目录树是移植者的第一入口 |
| `docs/01-layering.md:219–231`（§9 移植步骤） | 把「改 `board_f103c8.c` 的引脚表」改为「改 `board.json`，运行 `boardgen.py --write`，提交生成物」 | 否则移植文档与新的单一真源矛盾 |
| `README.md:249–263`（目录与职责） | 在 `platform/` 行后补 `board.json` 与生成物说明 | README 是外部读者的入口 |
| `README.md:774–782`（CI 表） | 三个作业各补一条「生成物漂移」步骤说明 | 与 8.2–8.4 一致 |

### 11.4 不需要改的条款

- `tools/check_layering.py` 的判定规则与 `tools/CHECKER.lock`：`README.md:724–725` 明确禁止；本方案只新增一个**调用**检查器函数的 CI 断言（8.4），不改脚本。
- `include/pm/` 的任何公共头：生成物不新增公共 API，`pm_*` 命名空间不变。
- `pm_timer_claim()`、`pm_pwm` 的兄弟通道同频判据、`pm_gpio` 的运行期配置：都是运行期语义，生成器只做静态诊断，不替代它们（`docs/00-contract.md:1090–1108`、`710–712`）。

---

## 十二、极简门面层与事件泵

> **与 AutoConfig 的关系：本章与第一～十一章互不依赖，可以单独先落地。**
> `include/pm/pm_easy.h` 不读取 `board.json`，不调用 `tools/boardgen.py`；AutoConfig 也不修改 `pm_easy.h`。两者唯一的交集是示例里把 `BOARD_UART_DEBUG` 作为 `hw_id` 传给 `PM_UART_INIT`。任一方案先合并不阻塞另一个；如果同时改 `README.md`、`CMakeLists.txt`、`docs/02-changelog.md`，只会有文本冲突，没有逻辑依赖。

### 12.1 目标与非目标

**目标**：让一个新人在不阅读 10 个模块头文件的情况下，用「声明 + 初始化 + 事件泵」三件事跑通 UART 回显。

| 做 | 不做 |
| --- | --- |
| `PM_UART_DEF` 把静态对象 + 静态缓冲区写成一行 | 不引入动态内存、不做运行期注册 |
| `PM_UART_INIT` 把 `pm_uart_cfg_t` 的样板字段收敛成一行 | 不新增错误码、不改变 `pm_uart_init` 的校验 |
| `pm_system_poll()` 统一排空各模块事件 | 不改变「ISR 只投递、主循环跑回调」的约定（`include/pm/pm_event.h:5–13`） |
| 提供 `CMakePresets.json` 与两个示例 | 不改变 `PM_BUILD_DEMO` 的语义，不把示例塞进 demo 目标 |

`pm_easy.h` 是**语法糖**：它只做声明与转调，不新增行为语义、不改变错误码、不改变 ISR 只投递的约定。任何 `pm_easy.h` 能做到的事，手写等价代码都能做到；反之，手写代码能做的事，`pm_easy.h` 不额外限制。

### 12.2 `include/pm/pm_easy.h`：静态声明宏

#### 12.2.1 宏定义

```c
#ifndef PM_EASY_H
#define PM_EASY_H

#include "pm_common.h"
#include "pm_event.h"
#include "pm_uart.h"
#include "pm_spi.h"
#include "pm_i2c.h"
#include "pm_adc.h"

/* File-scope only. Expands to exactly three static objects. */
#define PM_UART_DEF(name, rx_sz, tx_sz) \
    static pm_uart_t name; \
    static uint8_t   name##_rx_storage[(rx_sz)]; \
    static uint8_t   name##_tx_storage[(tx_sz)]

/* Optional initializer sugar; same fields as a hand-written pm_uart_cfg_t. */
#define PM_UART_INIT(name, hw_id_, baud_) \
    pm_uart_init(&(name), &(pm_uart_cfg_t){ \
        .hw_id      = (hw_id_), \
        .baudrate   = (baud_), \
        .parity     = PM_UART_PARITY_NONE, \
        .stop_bits  = PM_UART_STOP_1, \
        .data_bits  = 8u, \
        .rx_storage = name##_rx_storage, \
        .rx_size    = (uint16_t)sizeof(name##_rx_storage), \
        .tx_storage = name##_tx_storage, \
        .tx_size    = (uint16_t)sizeof(name##_tx_storage), \
    })

#endif /* PM_EASY_H */
```

设计约束：

- 宏**只在 `.c` 文件作用域使用**；`static` 意味着每个包含它的翻译单元各有一份对象。这是 C 的 `static` 语义，不是隐藏的全局注册。
- 不在宏里做 `rx_sz/tx_sz` 的编译期检查：尺寸/2 的幂规则由 `pm_uart_init()` 判定（`src/core/pm_uart.c:67–68`），宏复制一份就会形成第二份真源。宏只声明，不校验。
- 不把 `hw_id` 写死：`board_f103c8.h` 是板级头，`pm_easy.h` 是组件层头，不能反向依赖板级头；`hw_id` 由调用方传入。
- 不包装 `pm_uart_hw_*` / `pm_spi_hw_*` 等 ISR 钩子；这些钩子只允许 port 调用（`include/pm/pm_uart.h:78–80`）。

#### 12.2.2 展开示例 A：调试串口

宏：

```c
PM_UART_DEF(g_console, 256, 512);
```

等价展开：

```c
static pm_uart_t g_console;
static uint8_t   g_console_rx_storage[256];
static uint8_t   g_console_tx_storage[512];
```

#### 12.2.3 展开示例 B：BLE 串口

宏：

```c
PM_UART_DEF(g_ble, 64, 128);
```

等价展开：

```c
static pm_uart_t g_ble;
static uint8_t   g_ble_rx_storage[64];
static uint8_t   g_ble_tx_storage[128];
```

#### 12.2.4 初始化展开示例

宏：

```c
PM_UART_INIT(g_console, BOARD_UART_DEBUG, 115200u);
```

等价展开（与 `src/app/main.c:32–42` 的字段逐项一致）：

```c
pm_uart_init(&g_console, &(pm_uart_cfg_t){
    .hw_id      = BOARD_UART_DEBUG,
    .baudrate   = 115200u,
    .parity     = PM_UART_PARITY_NONE,
    .stop_bits  = PM_UART_STOP_1,
    .data_bits  = 8u,
    .rx_storage = g_console_rx_storage,
    .rx_size    = (uint16_t)sizeof(g_console_rx_storage),
    .tx_storage = g_console_tx_storage,
    .tx_size    = (uint16_t)sizeof(g_console_tx_storage),
});
```

`PM_UART_INIT` 的返回值仍是 `pm_err_t`，错误码与手写调用完全相同；宏不吞错误、不改错误码。示例必须检查返回值（`examples/01_uart_echo/main.c` 在失败时进 `error_loop`，与 `src/app/main.c:93–95` 同口径）。

### 12.3 归属与分层

| 问题 | 结论 | 依据 |
| --- | --- | --- |
| `pm_easy.h` 放哪一层 | `components` | `.arch-roles:30`：`include/pm/* = components`；不需要新增规则 |
| 谁 include 它 | APP / glue（`src/app/main.c` 或 `examples/*/main.c`） | `README.md:304–307` 的 APP 只 include 公共头 |
| 会不会破坏「厂商类型不出 port」 | 不会 | `pm_easy.h` 只 include `include/pm/*` 公共头；`pm_port.h` 本身也禁止厂商类型（`include/pm/pm_port.h:9–10`）。`pm_easy.h` 不 include `board_f103c8.h`、不 include `stm32f1xx.h` |
| `check_layering.py` 会不会报错 | 不会新增 ERROR | `include/pm/pm_easy.h` 命中 `components`；它 include 的 `pm_uart.h` 等也是 `components`，`pm_uart.h` 再 include `pm_port.h` 是上层到下层，不是反向依赖（`tools/check_layering.py:1670–1689`） |
| 宏会不会被判「宏间接越层」 | 不会 | 检查器只对展开到硬件调用/寄存器的宏报错（`tools/check_layering.py:1514–1517`）；`PM_UART_DEF` 只展开为声明，`PM_UART_INIT` 只展开为 `pm_uart_init` |
| 是否会触发「跨模块全局变量」 | 不会 | 展开结果都是 `static`，检查器跳过 `static` 声明（`tools/check_layering.py:565–575`） |

> 唯一需要人工确认的边界：`pm_easy.h` 不得 include `pm_platform.h` 或任何 `board_*.h`。示例里 `pm_platform_init()` 由 `examples/01_uart_echo/main.c` 自己 include，不由 `pm_easy.h` 代劳。

### 12.4 统一事件泵 `pm_system_poll()`

#### 12.4.1 注册机制：编译期 `static` 数组

不使用链表、不使用 `malloc`、不使用链接段扫描、不依赖构造函数。注册表就是调用方 TU 里的一个 `static const` 函数指针数组：

```c
typedef bool (*pm_system_service_t)(void);

#ifndef PM_SYSTEM_MAX_SOURCES
#define PM_SYSTEM_MAX_SOURCES 8u
#endif

/* Each per-module adapter pops exactly one event and dispatches it. */
#define PM_UART_SERVICE_DEF(name, cb, ctx) \
    static bool name##_pm_service(void) { \
        return pm_uart_poll(&(name), NULL, (cb), (ctx)); \
    }

#define PM_SPI_SERVICE_DEF(name, cb, ctx) \
    static bool name##_pm_service(void) { \
        return pm_spi_poll(&(name), NULL, (cb), (ctx)); \
    }

#define PM_I2C_SERVICE_DEF(name, cb, ctx) \
    static bool name##_pm_service(void) { \
        return pm_i2c_poll(&(name), NULL, (cb), (ctx)); \
    }

#define PM_ADC_SERVICE_DEF(name, cb, ctx) \
    static bool name##_pm_service(void) { \
        return pm_adc_poll(&(name), NULL, (cb), (ctx)); \
    }

#define PM_SERVICE(name) name##_pm_service
```

使用方式（所有宏在同一个 `.c` 文件作用域，顺序固定）：

```c
PM_UART_DEF(g_console, 256, 512);
PM_UART_SERVICE_DEF(g_console, on_console, NULL);
PM_UART_DEF(g_ble, 64, 128);
PM_UART_SERVICE_DEF(g_ble, on_ble, NULL);
PM_SYSTEM_DEFINE(PM_SERVICE(g_console), PM_SERVICE(g_ble));
```

展开后的注册表（只展示与注册有关的部分）：

```c
static bool g_console_pm_service(void)
{ return pm_uart_poll(&g_console, NULL, on_console, NULL); }

static bool g_ble_pm_service(void)
{ return pm_uart_poll(&g_ble, NULL, on_ble, NULL); }

static const pm_system_service_t s_pm_services[] = {
    g_console_pm_service,
    g_ble_pm_service,
};
```

约束：

- 注册是**显式列表**，不是自动发现。新增一个对象却忘了加 `PM_SERVICE(...)`，它的事件不会被泵处理；这是可检查的（`grep` 注册表），但不会在运行期报错。
- 一个 TU 只能有一个 `PM_SYSTEM_DEFINE`；`PM_STATIC_ASSERT` 的 tag 固定，重复定义会在编译期冲突。
- `PM_ARRAY_SIZE(s_pm_services) <= PM_SYSTEM_MAX_SOURCES` 由 `PM_STATIC_ASSERT` 在编译期检查；超过就编译失败，不会运行期截断。

#### 12.4.2 `PM_SYSTEM_DEFINE` 与排空语义

```c
#define PM_SYSTEM_DEFINE(...) \
    static const pm_system_service_t s_pm_services[] = { __VA_ARGS__ }; \
    PM_STATIC_ASSERT(PM_ARRAY_SIZE(s_pm_services) <= PM_SYSTEM_MAX_SOURCES, \
                     pm_system_too_many_sources); \
    static unsigned s_pm_cursor; \
    static inline bool pm_system_poll(unsigned max_events, unsigned *dispatched) \
    { \
        unsigned total = 0u; \
        unsigned n = (unsigned)PM_ARRAY_SIZE(s_pm_services); \
        unsigned start = s_pm_cursor % n; \
        unsigned budget = (max_events == 0u) ? (n * PM_EVTQ_DEPTH) : max_events; \
        bool more = false; \
        bool capped = false; \
        unsigned k; \
        for (k = 0u; k < n; ++k) { \
            unsigned idx = (start + k) % n; \
            unsigned drained = 0u; \
            while ((drained < PM_EVTQ_DEPTH) && (total < budget) && \
                   s_pm_services[idx]()) { \
                ++drained; \
                ++total; \
            } \
            if (drained >= PM_EVTQ_DEPTH) { \
                capped = true; \
            } \
            if (total >= budget) { \
                more = true; \
                break; \
            } \
        } \
        s_pm_cursor = (start + 1u) % n; \
        if (dispatched != NULL) { \
            *dispatched = total; \
        } \
        return more || capped; \
    }
```

**排空规则（必须按这条实现）**：

| 规则 | 定义 |
| --- | --- |
| 单次调用预算 | `max_events == 0` 时取默认 `N = PM_ARRAY_SIZE(s_pm_services) * PM_EVTQ_DEPTH`；否则取调用方给的 `max_events` |
| 每个源的单次上限 | 每个源最多连续取 `PM_EVTQ_DEPTH` 个事件，防止一个源独占预算 |
| 单次调用总上限 | 最多派发 `N` 个事件；达到 `N` 立即返回 |
| 遍历顺序 | 从 `s_pm_cursor` 开始轮转；游标每次调用前进一个源，避免固定顺序饿死后面的源 |
| 返回值 `true` | 预算在本轮用尽，**或**某个源达到了单次上限 `PM_EVTQ_DEPTH`；**可能**还有事件，调用方应再次调用（或下一轮主循环再调用） |
| 返回值 `false` | 本轮没有用尽预算、也没有源达到单次上限，且每个源都返回了「队列空」；可以认为已排空 |
| `dispatched` | 本次实际派发的事件数；允许传 `NULL` |

**N 的取值依据**：`PM_EVTQ_DEPTH` 是每个对象事件队列的固定深度 `8u`（`include/pm/pm_event.h:20`）。队列按 `(id, src)` 去重（`include/pm/pm_event.h:7–12`），所以一次「最多 8 个」的访问足以取空一个源的当前快照；`N = 源数 × 8` 保证默认调用能给每个源一次完整快照的排空机会。若某个源在调用期间超过 8 个事件，`capped` 会让返回值保持 `true`，下一次调用继续取；如果队列真的满了，`dropped` 计数会增加（`include/pm/pm_event.h:11–12`），不会被静默吞掉。

**与 `main.c` 现有写法的关系**：`src/app/main.c:63–65` 用 `while (pm_uart_poll(...))` 排空。`pm_system_poll` 的默认预算等价于「每个源最多 8 次」，对单 UART 就是 `while` 最多 8 次；如果希望严格排空到空，调用方写：

```c
unsigned n;
while (pm_system_poll(0u, &n)) {
    /* budget hit; keep draining */
}
```

如果希望限制单轮延迟（比如 1 ms 主循环），就只调用一次，并用 `n` 观察本轮的派发量，把剩余留到下一轮；不要在外层再无界 `while`，否则高事件率下会饿死 LED/心跳等工作。

**必须明确的非语义**：

- `pm_system_poll` **不读 RX 字节**。`PM_EVT_UART_RX_DATA` 只表示「RX 环里有数据」，回调里仍要调用 `pm_uart_read`（`include/pm/pm_uart.h:64–66`）。泵不替调用方搬数据，也不增加缓冲区。
- `pm_system_poll` **不做流控**。RX 环满、TX 环满仍由 `pm_uart_read/write` 的 `PM_ERR_AGAIN` 表达；`dropped` 仍可观测。泵只解决「事件派发样板」，不解决背压。
- `pm_system_poll` **不可重入**，只能在主循环/线程上下文调用；回调里不得再次调用它。ISR 仍只允许 `pm_*_hw_*` 钩子（`include/pm/pm_event.h:5–6`、`include/pm/pm_uart.h:12–15`）。
- 所有注册对象必须在第一次调用前完成 `init`；泵不 init、不 deinit、不加锁。

#### 12.4.3 完整调用示例

```c
#include "pm_easy.h"
#include "pm_platform.h"
#include "board_f103c8.h"

static uint32_t s_errors;
PM_UART_DEF(g_console, 256, 512);

static void on_console(pm_uart_t *u, const pm_evt_t *evt, void *ctx)
{
    uint8_t buf[32];
    size_t  got = 0u;
    PM_UNUSED(ctx);

    if (evt->id == PM_EVT_UART_RX_DATA) {
        while ((pm_uart_read(u, buf, sizeof(buf), &got) == PM_OK) && (got > 0u)) {
            /* Demo simplicity: a full TX ring drops the tail; a product
             * should retry or check pm_uart_get_stats(). */
            (void)pm_uart_write(u, buf, got, NULL, PM_UART_TIMEOUT_NOW);
        }
    } else if (evt->id == PM_EVT_UART_ERROR) {
        ++s_errors;
    }
}

PM_UART_SERVICE_DEF(g_console, on_console, NULL);
PM_SYSTEM_DEFINE(PM_SERVICE(g_console));

int main(void)
{
    unsigned n;
    pm_platform_init();
    if (PM_UART_INIT(g_console, BOARD_UART_DEBUG, 115200u) != PM_OK) {
        for (;;) { }
    }
    for (;;) {
        (void)pm_system_poll(0u, &n);
    }
}
```

这段代码与 `src/app/main.c` 的 `uart_service()`（`54–66`）行为等价：先读 RX 环，再写回；事件回调只在主循环执行。

### 12.5 `CMakePresets.json` 与两个示例

#### 12.5.1 为什么需要两个 presets 文件

CMake presets 是**按源目录**生效的：在根目录执行 `cmake --preset` 只会配置根 `CMakeLists.txt`，不会配置 `tests/host`。因此：

| 文件 | 覆盖范围 | 命令 |
| --- | --- | --- |
| `CMakePresets.json`（根） | 固件与示例 | `cmake --preset firmware` / `firmware-examples` |
| `tests/host/CMakePresets.json` | 主机单测 | 在 `tests/host` 下 `cmake --preset host`、`ctest --preset host` |

`version` 用 **2**，对应 CMake 3.20；README 的最低版本承诺是 CMake ≥ 3.20（`README.md:323`）。不使用 workflow presets（需要 CMake 3.25），也不把最低版本抬高。

#### 12.5.2 根 `CMakePresets.json`

```json
{
  "version": 2,
  "cmakeMinimumRequired": { "major": 3, "minor": 20, "patch": 0 },
  "configurePresets": [
    {
      "name": "firmware",
      "displayName": "F103 firmware (arm-none-eabi-gcc)",
      "generator": "Ninja",
      "binaryDir": "${sourceDir}/build-arm",
      "cacheVariables": {
        "CMAKE_BUILD_TYPE": "Release",
        "CMAKE_TOOLCHAIN_FILE": "${sourceDir}/cmake/arm-gcc-toolchain.cmake",
        "PM_BUILD_DEMO": "ON",
        "PM_BUILD_EXAMPLES": "OFF"
      }
    },
    {
      "name": "firmware-examples",
      "displayName": "F103 firmware + pm_easy examples",
      "inherits": "firmware",
      "binaryDir": "${sourceDir}/build-arm-examples",
      "cacheVariables": { "PM_BUILD_EXAMPLES": "ON" }
    }
  ],
  "buildPresets": [
    { "name": "firmware", "configurePreset": "firmware" },
    { "name": "firmware-examples", "configurePreset": "firmware-examples" }
  ]
}
```

工具链路径仍按 `cmake/arm-gcc-toolchain.cmake` 的三级解析（`README.md:323–330`）：`-DTOOLCHAIN_ROOT` > 环境变量 `TOOLCHAIN_ROOT` > `PATH`。preset 不写死工具链绝对路径。

#### 12.5.3 `tests/host/CMakePresets.json`

```json
{
  "version": 2,
  "cmakeMinimumRequired": { "major": 3, "minor": 20, "patch": 0 },
  "configurePresets": [
    {
      "name": "host",
      "generator": "Ninja",
      "binaryDir": "${sourceDir}/build",
      "cacheVariables": { "CMAKE_BUILD_TYPE": "Debug" }
    }
  ],
  "buildPresets": [
    { "name": "host", "configurePreset": "host" }
  ],
  "testPresets": [
    {
      "name": "host",
      "configurePreset": "host",
      "output": { "outputOnFailure": true }
    }
  ]
}
```

`binaryDir` 是 `tests/host/build`，命中 `.gitignore:2` 的 `build*/`，不会入库。

#### 12.5.4 根 `CMakeLists.txt` 的最小改动

在 demo 块（`CMakeLists.txt:153–203`）**之后**追加，不改 demo 的条件、源列表或链接参数：

```cmake
# --------------------------------------------------------------------- examples
# 顶层与子工程都默认 OFF：示例必须显式打开，不会污染消费者工程。
option(PM_BUILD_EXAMPLES "Build pm_easy examples" OFF)
if(PM_BUILD_EXAMPLES)
    add_subdirectory(examples/01_uart_echo)
    add_subdirectory(examples/02_cubemx_integrate)
endif()
```

- `PM_BUILD_DEMO` 的语义完全不变：顶层默认 ON、子工程默认 OFF（`CMakeLists.txt:153–158`、`README.md:301`）。
- 示例只在 `PM_BUILD_EXAMPLES=ON` 时加入；默认 OFF，不会往消费者工程里加可执行文件。
- `add_library(pm INTERFACE ...)`（`CMakeLists.txt:139–143`）不动；示例只 `target_link_libraries(... pm)`。

#### 12.5.5 `examples/01_uart_echo`

目录：

```
examples/01_uart_echo/
├── CMakeLists.txt
├── main.c
└── README.md
```

`main.c` 就是 12.4.3 的完整示例，约 30 行；不出现 HAL、寄存器、`#include "stm32f1xx.h"`。

`CMakeLists.txt` 复刻 demo 的启动文件/链接脚本用法（`CMakeLists.txt:160–203` 是模板），但目标名独立：

```cmake
add_executable(pm_easy_uart_echo
    main.c
    ${PM_PLATFORM}/startup_stm32f103xb.s
    ${PM_ROOT}/third_party/cmsis/device/source/system_stm32f1xx.c
)
target_link_libraries(pm_easy_uart_echo PRIVATE pm)
target_link_options(pm_easy_uart_echo PRIVATE
    -T${PM_PLATFORM}/stm32f103c8.ld
    --specs=nano.specs --specs=nosys.specs
    -Wl,--gc-sections
    -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/pm_easy_uart_echo.map
)
```

构建产物：`build-arm-examples/examples/01_uart_echo/pm_easy_uart_echo.bin`。

#### 12.5.6 `examples/02_cubemx_integrate`

这个示例不是完整 CubeMX 工程（本仓没有 CubeMX 生成的 HAL 工程），而是**可编译的集成片段**：

```
examples/02_cubemx_integrate/
├── CMakeLists.txt
├── app_pm.c
├── app_pm.h
└── README.md
```

`app_pm.c` 只 include 公共头与 `pm_easy.h`，不 include 任何厂商头、不 include `board_f103c8.h`；`hw_id` 与波特率由 `app_pm_init()` 的入参传入：

```c
#include "pm_easy.h"
#include "app_pm.h"

static uint32_t s_errors;
PM_UART_DEF(app_uart, 128, 256);

static void on_app_evt(pm_uart_t *u, const pm_evt_t *evt, void *ctx)
{
    PM_UNUSED(ctx);
    if (evt->id == PM_EVT_UART_ERROR) {
        ++s_errors;
    }
    /* RX_DATA: 调用方在这里 pm_uart_read()；泵不搬字节。 */
    PM_UNUSED(u);
}

PM_UART_SERVICE_DEF(app_uart, on_app_evt, NULL);
PM_SYSTEM_DEFINE(PM_SERVICE(app_uart));

void app_pm_init(uint8_t hw_id, uint32_t baud)
{
    (void)PM_UART_INIT(app_uart, hw_id, baud);
}

void app_pm_step(void)
{
    unsigned n;
    (void)pm_system_poll(0u, &n);
}
```

`CMakeLists.txt` 只做**对象库语法检查**，不链接、不冒充固件：

```cmake
add_library(pm_cubemx_integrate_check OBJECT app_pm.c)
target_include_directories(pm_cubemx_integrate_check PRIVATE
    ${PM_ROOT}/include/pm ${PM_ROOT}/include
)
target_compile_options(pm_cubemx_integrate_check PRIVATE
    ${PM_CPU_FLAGS} ${PM_WARN_FLAGS}
)
```

`README.md` 给出 CubeMX 侧的四步（这是唯一需要人读的集成说明）：

1. 复制 `include/pm/`、`src/core/`、`src/common/`、`src/osal/`、`src/port/stm32f1/`、`platform/stm32f103/` 到工程；
2. 把 `app_pm.c/.h` 放进 `Core/Src`、`Core/Inc`；
3. 在 `main.c` 的 `/* USER CODE BEGIN 2 */` 调 `app_pm_init(BOARD_UART_DEBUG, 115200u)`；
4. 在 `while (1)` 里调 `app_pm_step()`；不要在 CubeMX 里同时生成 USART2 的初始化，否则会和 port 的 UART 初始化重复。

#### 12.5.7 README 与 changelog 必须同步

README 当前把 CMake presets 明确列为**不提供**：

- `README.md:83`：「此外当前不提供：DMA 通用抽象、Flash、看门狗、FreeRTOS 集成、CMake presets；」
- `README.md:829`：「尚未接入 CMake presets（CI 已接入，见「四层架构检查与 CI」）；」

加入 presets 后，这两处必须改：

| 文件/位置 | 改动 |
| --- | --- |
| `README.md:83` | 从「不提供」列表删掉 `CMake presets`，改为「提供根目录与 `tests/host` 的 CMake presets（CMake ≥ 3.20）」 |
| `README.md:829` | 改为「已接入 CMake presets：根目录 `firmware` / `firmware-examples`，`tests/host` 的 `host`」 |
| `README.md` 目录树（`README.md:249–263`） | 加 `include/pm/pm_easy.h`、`examples/`、`CMakePresets.json` |
| `README.md` 构建段（`README.md:321–340`） | 加 preset 的两条命令，保留原来的手动命令 |
| `docs/02-changelog.md` 顶部（`docs/02-changelog.md:1–6` 的规则） | 新增一条版本记录：`pm_easy.h`、`pm_system_poll`、CMake presets、两个示例；**明确写「CMake presets 从『不提供』改为『提供』，属于对外承诺变化」** |

changelog 建议条目（版本号由维护者定，不要伪造发布日期）：

```markdown
## vX.Y.Z（未发布）

**新增极简门面 `pm_easy.h`、统一事件泵与 CMake presets**，纯增量，不改既有 API 签名与错误码。

- 新增 header-only `include/pm/pm_easy.h`：`PM_UART_DEF` / `PM_UART_INIT` 等静态声明与初始化语法糖，
  展开后仍是调用方的 `static` 对象与静态缓冲区，不引入动态内存。
- 新增 `pm_system_poll()`（由 `PM_SYSTEM_DEFINE` 在调用方 TU 内定义 `static inline`）：
  编译期 `static` 数组注册，无链表、无 malloc；默认预算 `源数 × PM_EVTQ_DEPTH`，支持轮转与排空。
- 新增根 `CMakePresets.json` 与 `tests/host/CMakePresets.json`（version 2，CMake ≥ 3.20）。
- 新增 `examples/01_uart_echo` 与 `examples/02_cubemx_integrate`；`PM_BUILD_EXAMPLES` 默认 OFF，
  `PM_BUILD_DEMO` 语义不变。
- README 的「当前不提供 CMake presets」改为「提供」；这是对外承诺变化，不是内部重构。
```

### 12.6 验收标准：从 clone 到板子跑通

#### 12.6.1 可检查的硬指标

| 指标 | 判据 | 检查方式 |
| --- | --- | --- |
| 示例代码行数 | `examples/01_uart_echo/main.c` ≤ 40 行（含空行/注释）；非空非注释 ≤ 30 行 | `wc -l` + `grep -v` |
| 手写样板项 | 用户只写 4 类东西：`PM_UART_DEF`、`PM_UART_INIT`、1 个回调、`PM_SYSTEM_DEFINE`；不写启动文件、链接脚本、时钟树、HAL 初始化 | 审查 `main.c` |
| 厂商头 | 示例 `main.c` 不出现 `stm32f1xx.h`、`HAL_`、`GPIO_TypeDef` | `grep -nE 'stm32|HAL_|GPIO_TypeDef'` 为空 |
| 构建路径 | `cmake --preset firmware-examples` + `cmake --build --preset firmware-examples` 产出 `.bin` | 两条命令退出 0 |
| 板端回显 | 115200 8N1，输入 1 字节，收到同字节 | 串口终端 |
| 未污染 demo | `PM_BUILD_DEMO` 的默认值与目标源列表不变；`PM_BUILD_EXAMPLES=OFF` 时 `pm_f103_demo` 仍可单独构建 | `cmake --preset firmware` + 构建 |

#### 12.6.2 「五分钟」怎么验证，而不是宣传语

定义口径（必须写进 `examples/01_uart_echo/README.md`）：

- **计时范围**：`git clone` 开始 → 串口终端第一次看到回显字节。**不含**安装 `arm-none-eabi-gcc`、驱动、ST-Link 工具的时间；含 clone、configure、build、烧录、打开串口、输入一个字符。
- **参考环境**：干净 Linux x86_64；`arm-none-eabi-gcc` 14.x、CMake ≥ 3.20、Ninja、ST-Link、USB 串口；网络可用（clone 用）。
- **测量方法**：找 3 位没看过本仓的人，各自从空目录开始，用 `date +%s` 记录起止（或在脚本里打时间戳）；取中位数。
- **判定**：中位数 ≤ 5:00 且 12.6.1 全部通过 → README 可以写「五分钟内跑通」；中位数 > 5:00 → **删掉这句宣传**，只保留「两条命令构建 + 示例行数」的事实，不调参凑数。
- **记录**：在 `examples/01_uart_echo/README.md` 写「Measured on <date>, 3 runs, median <time>」；没有这行记录，就不允许在 README 写时间承诺。

> 不承诺「一条命令」：CMake 3.20 没有 workflow presets（需要 3.25）。两条命令（configure + build）是最小可移植路径；如果未来把最低版本提到 3.25，可以再加 workflow preset，但那是另一个对外承诺变化，必须同样更新 README 与 changelog。

### 12.7 风险与缓解

| 风险 | 表现 | 缓解 |
| --- | --- | --- |
| 门面成为绕过契约的后门 | 用户在 `pm_easy.h` 里加“方便”的 HAL 调用、直接碰 `pm_uart_t` 内部字段、或包装 `pm_uart_hw_*` | `pm_easy.h` 只做声明与转调；不 include 厂商头/板级头；不新增 `pm_*` 函数；契约补一句「门面不新增语义」。评审时把 `pm_easy.h` 当公共头审，不当工具头 |
| 两套 API 并存导致文档分叉 | README 只讲 easy、不讲 `pm_uart_init`，错误码/背压说明丢失 | `pm_*.h` 仍是唯一规范源；`pm_easy.h` 头部注明「sugar over pm_uart_init/pm_uart_poll」；示例同时展示展开后的等价代码；changelog 明确「无新错误码」 |
| 宏调试困难 | 断点停在展开代码、名字被 `##` 拼接、IDE 看不到类型 | 宏只做声明与一次转调，不嵌套控制流；提供 12.2 的展开对照；需要时用 `-save-temps` 或 IDE 的 Expand Macro；`name##_storage` 命名固定可预测 |
| 事件泵掩盖背压 | 用户以为 `pm_system_poll` 会搬 RX 数据/扩缓冲区，结果 RX 环溢出 | 文档与示例明确：泵只派发事件，`pm_uart_read` 仍要调用；`dropped` 仍可观测；示例在错误回调里统计 `PM_EVT_UART_ERROR`；不把 `pm_system_poll` 描述成“解决丢数据” |
| 注册遗漏 | 新增对象忘了 `PM_SERVICE(...)`，事件永远不派发 | 注册表是显式列表，评审可 grep；示例把 `DEF`/`SERVICE_DEF`/`SYSTEM_DEFINE` 放在连续三行；不引入自动发现，避免“看不见的链接段魔法” |
| 预算/饿死 | 一个高事件率源占满预算，后面的源得不到处理 | 每源单次上限 `PM_EVTQ_DEPTH`；游标轮转；默认预算 `源数 × 8`；需要严格排空时调用方 `while`，需要低延迟时单次调用并观察 `n` |
| 示例污染 demo | 打开 examples 后 `pm_f103_demo` 多出源文件/宏 | 独立 `PM_BUILD_EXAMPLES`，默认 OFF；demo 块 `CMakeLists.txt:153–203` 不动；示例只链接 `pm` |
| 抬高 CMake 最低版本 | 用了 workflow presets 或 version 3，3.20 用户无法配置 | presets 固定 `version: 2`；不使用 workflow presets；README 仍写 CMake ≥ 3.20 |
| README 承诺前后矛盾 | 文档一边说“不提供 presets”，一边给 preset 命令 | 12.5.7 的 README/changelog 同步是合并门槛；CI 不做文档一致性检查，靠评审清单 |

### 12.8 与 AutoConfig 的并行关系（结论）

| 维度 | AutoConfig（一～十一章） | 门面/事件泵（十二章） |
| --- | --- | --- |
| 依赖 | `board.json` → `boardgen.py` → `board_f103c8_ids.h/.c` | `pm_easy.h` → `pm_uart_init/poll` 等既有 API |
| 是否互相调用 | 否 | 否 |
| 共享 | 示例里的 `BOARD_UART_DEBUG` 常量 | 同左；ID 由 AutoConfig 维护，门面只接收 `uint8_t hw_id` |
| 合并顺序 | 可先 M0/M1/M2 | 可先合入；即使 AutoConfig 尚未落地，示例用现有 `BOARD_UART_DEBUG` 也能构建 |
| 冲突面 | README、CMake、changelog 的文本 | 同左；逻辑上无冲突 |
| 回滚 | 回滚 M2 生成物即可 | 删除 `pm_easy.h`、`examples/`、presets，恢复 README/changelog；不涉及 core |

**并行落地的验收**：先合十二章时，`--check` 不涉及；`firmware` / `host-tests` / `layering` 仍应全绿。先合 AutoConfig 时，十二章的示例只用 `BOARD_UART_DEBUG`，不依赖 `board_f103c8.c` 是否生成。两条线都合入后，再跑一次完整 CI 即可，不需要额外的集成 PR。

---

## 附录 A：M1 报告的最小格式

```text
boardgen 0.1.0
input: platform/stm32f103/board.json
input-sha256: <...>
families:
  gpio    ids=0..4  count=5   used=5
  uart    ids=0..2  count=3   used=1   holes=[0,2]
  spi     ids=0..1  count=2   used=2
  i2c     ids=0..0  count=1   used=1
  adc     ids=0..1  count=2   used=2
  pwm     ids=0..2  count=3   used=3
  timer   ids=2..4  count=-   used=3
  tone    ids=0..0  count=1   used=1
  track   ids=0..0  count=1   used=1
  encoder ids=0..0  count=1   used=1
pins:
  A0  pwm:BOARD_PWM_MOTOR_A
  A1  pwm:BOARD_PWM_MOTOR_B
  A2  uart:BOARD_UART_DEBUG(tx)
  A3  uart:BOARD_UART_DEBUG(rx)
  A4  adc:BOARD_ADC_NTC
  A5  adc:BOARD_ADC_POT | spi:BOARD_SPI_1(sck)
  A6  gpio:BOARD_GPIO_LED_BLUE | spi:BOARD_SPI_1(miso)
  A7  gpio:BOARD_GPIO_LED_GREEN | spi:BOARD_SPI_1(mosi)
  A8  encoder:BOARD_ENCODER_LEFT(a)
  A9  encoder:BOARD_ENCODER_LEFT(b) | uart:USART1(tx)   # WARN SHARED_PIN
  A10 uart:USART1(rx)
  B0  gpio:BOARD_GPIO_LED_RED
  B6  i2c:BOARD_I2C_1(scl)
  B7  i2c:BOARD_I2C_1(sda)
  B8  pwm:BOARD_PWM_SERVO
  B9  tone:BOARD_TONE_BUZZER
  B10 uart:USART3(tx)
  B11 uart:USART3(rx)
  B12 gpio:BOARD_GPIO_KEY1
  B13 gpio:BOARD_GPIO_KEY2 | spi:BOARD_SPI_2(sck)
  B14 track:BOARD_TRACK_LEFT | spi:BOARD_SPI_2(miso)
  B15 spi:BOARD_SPI_2(mosi) | encoder:BOARD_ENCODER_LEFT(button)
timers:
  TIM2: pwm:BOARD_PWM_MOTOR_A(CH1), pwm:BOARD_PWM_MOTOR_B(CH2)  # INFO same period
  TIM3: tone:BOARD_TONE_BUZZER
  TIM4: pwm:BOARD_PWM_SERVO(CH3)
dma:
  DMA1_Channel2 spi:BOARD_SPI_1(rx)
  DMA1_Channel3 spi:BOARD_SPI_1(tx)
  DMA1_Channel4 spi:BOARD_SPI_2(rx)
  DMA1_Channel5 spi:BOARD_SPI_2(tx)
conflicts:
  WARN  SHARED_PIN A9  uart:USART1(tx) / encoder:BOARD_ENCODER_LEFT(b)
  WARN  SHARED_PIN A5  adc:BOARD_ADC_POT / spi:BOARD_SPI_1(sck)
  WARN  SHARED_PIN A6  gpio:BOARD_GPIO_LED_BLUE / spi:BOARD_SPI_1(miso)
  WARN  SHARED_PIN A7  gpio:BOARD_GPIO_LED_GREEN / spi:BOARD_SPI_1(mosi)
  WARN  SHARED_PIN B13 gpio:BOARD_GPIO_KEY2 / spi:BOARD_SPI_2(sck)
  WARN  SHARED_PIN B14 track:BOARD_TRACK_LEFT / spi:BOARD_SPI_2(miso)
  WARN  SHARED_PIN B15 encoder:BOARD_ENCODER_LEFT(button) / spi:BOARD_SPI_2(mosi)
  INFO  TIM2 shared period: BOARD_PWM_MOTOR_A/B must use the same freq
  ERROR NSS_HARD PA4/PB12 occupied by NTC/KEY1
```

输出必须按族、id、端口、pin 排序；同一输入两次运行的字节一致。

## 附录 B：关键文件行号索引

| 事实 | 引用 |
| --- | --- |
| 换板只改板级表 | `README.md:56`、`README.md:313`、`docs/01-layering.md:219–231` |
| 检查器不改判定规则 | `README.md:719–725` |
| 分层 ignore / board 角色 | `.arch-roles:8–9`、`.arch-roles:40`、`.arch-roles:43` |
| 板级数据属于 bsp | `docs/00-contract.md:74–75` |
| UNSET 语义 | `docs/00-contract.md:1282–1287` |
| 定时器仲裁判据 | `docs/00-contract.md:1090–1108`、`1110–1127` |
| 外部占用探测 hw_id 2/3/4 | `docs/00-contract.md:1192–1195` |
| GPIO/SPI/I2C/ADC/PWM 本板引脚 | `docs/00-contract.md:739–751`、`README.md:823` |
| Track/SPI2 互斥 | `docs/00-contract.md:983–987` |
| Encoder 引脚/按键 | `docs/00-contract.md:1033–1040` |
| board 头枚举 | `platform/stm32f103/board_f103c8.h:11–104` |
| board 表 | `platform/stm32f103/board_f103c8.c:9–98` |
| UART 硬编码引脚 | `src/port/stm32f1/pm_port_stm32f1.c:211–233` |
| PWM timer_index 索引 | `src/port/stm32f1/pm_port_stm32f1.c:1462–1464`、`1484–1490`、`1609–1621` |
| port ctx extern | `src/port/stm32f1/pm_port_stm32f1.h:23–24、42、58、72、90、105、121、142` |
| 生成物编译位置 | `CMakeLists.txt:115–119` |
| C 标准 | `CMakeLists.txt:11`、`tests/host/CMakeLists.txt:5` |
| mock 上界 | `tests/host/pm_port_mock.h:9–21` |
| 检查器扫描/忽略/角色 | `tools/check_layering.py:253–256`、`409–454`、`457–480` |
| 未分层只 NOTE | `tools/check_layering.py:1762–1766` |
| 检查器版本比对字段 | `tools/check_layering.py:1416–1428` |
| CI 三作业 | `.github/workflows/ci.yml:12–61` |
| LF 约束 | `.gitattributes:2` |
| build 目录忽略 | `.gitignore:2` |

---

*本方案基于只读克隆 `/tmp/stm32-peripheral-model` 核对，未修改仓库。*







