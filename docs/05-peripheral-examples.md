# 外设最小用法

## GPIO

```c
#include "pm_gpio.h"
#include "board_f103c8.h"

pm_gpio_pin_t led = { .id = BOARD_GPIO_LED_BLUE };
pm_gpio_cfg_t cfg = {
    .dir = PM_GPIO_DIR_OUT,
    .pull = PM_GPIO_PULL_NONE,
    .speed = PM_GPIO_SPEED_LOW,
    .initial_level = PM_GPIO_LEVEL_LOW,
};

(void)pm_gpio_configure(led, &cfg);
(void)pm_gpio_toggle(led);
```

## UART（异步、非阻塞）

```c
static pm_uart_t s_uart;
static uint8_t   s_rx[256];
static uint8_t   s_tx[512];

static const pm_uart_cfg_t cfg = {
    .hw_id = BOARD_UART_DEBUG,      /* USART2, PA2/PA3 */
    .baudrate = 115200,
    .parity = PM_UART_PARITY_NONE,
    .stop_bits = PM_UART_STOP_1,
    .data_bits = 8,
    .rx_storage = s_rx, .rx_size = sizeof(s_rx),
    .tx_storage = s_tx, .tx_size = sizeof(s_tx),
};

(void)pm_uart_init(&s_uart, &cfg);

/* 主循环里 */
size_t got;
if (pm_uart_read(&s_uart, buf, sizeof(buf), &got) == PM_OK) {
    (void)pm_uart_write(&s_uart, buf, got, NULL, PM_UART_TIMEOUT_NOW);
}
pm_evt_t evt;
while (pm_uart_poll(&s_uart, &evt, NULL, NULL)) {
    /* 处理 RX_DATA / TX_DONE / ERROR */
}
```

关键行为：

- `pm_uart_write` 只入队，不忙等发送完成；
- 接收字节全部由 ISR 搬进环形缓冲，主循环读取；
- 用户回调只在 `pm_uart_poll` 里执行，永远不在中断上下文；
- 缓冲区满时丢数据并计数，可通过 `pm_uart_get_stats` 观测。

## SPI（主机、全双工）

```c
static pm_spi_t s_spi;
static uint8_t  s_tx[4];
static uint8_t  s_rx[4];

static const pm_spi_cfg_t spi_cfg = {
    .hw_id     = BOARD_SPI_2,       /* PB13/PB14/PB15，与 KEY2/循迹/编码器按键复用 */
    .clock_hz  = 1000000,
    .mode      = PM_SPI_MODE_0,
    .bit_order = PM_SPI_MSB_FIRST,
    .nss       = PM_SPI_NSS_SOFT,   /* 片选由 GPIO 控制 */
    .use_dma   = false,
};

(void)pm_spi_init(&s_spi, &spi_cfg);

size_t done;
pm_err_t rc = pm_spi_transfer(&s_spi, s_tx, s_rx, 4, &done, 10);
if (rc == PM_OK) {
    /* done == 4，s_rx 已收到 4 字节 */
}
```

- `timeout > 0` 时等待完成，到期自动中止并返回 `PM_ERR_TIMEOUT`，`done` 是已时钟出的字节数；
- `timeout == 0` 启动后立即返回，未完成返回 `PM_ERR_AGAIN`；此后 `tx/rx` 归驱动借用，
  直到 `pm_spi_poll` 取到 `PM_EVT_SPI_DONE` 或 `PM_EVT_SPI_ERROR` 才能复用；
- `use_dma = true` 走 DMA1 通道；DMA 初始化失败直接返回错误，不静默降级；
- 完成/错误中断只清标志、计数、投递事件，用户回调只经 `pm_spi_poll` 在主循环执行。

完整规则见 [docs/00-contract.md](00-contract.md) 第 11 节。

## I2C（主机、中断状态机）

```c
static pm_i2c_t s_i2c;
static const uint8_t s_trigger[] = {0xAC, 0x33, 0x00};
static uint8_t s_buf[6];

static const pm_i2c_cfg_t i2c_cfg = {
    .hw_id    = BOARD_I2C_1,       /* PB6 SCL / PB7 SDA */
    .clock_hz = 100000,
};

/* 传感器上电且校准就绪后，触发一次测量。 */
size_t done;
pm_err_t rc = pm_i2c_init(&s_i2c, &i2c_cfg);
if (rc == PM_OK) {
    rc = pm_i2c_write(&s_i2c, 0x38, s_trigger, sizeof(s_trigger), &done, 100u);
}
if (rc == PM_OK) {
    pm_osal_delay_ms(80u);
    rc = pm_i2c_read(&s_i2c, 0x38, s_buf, sizeof(s_buf), &done, 100u);
}
if (rc == PM_OK && (s_buf[0] & 0x80u) == 0u) {
    /* done == 6，测量已完成。 */
}

pm_evt_t evt;
while (pm_i2c_poll(&s_i2c, &evt, NULL, NULL)) {
    /* I2C_DONE / I2C_ERROR */
}
```

- 提供 `pm_i2c_write` / `pm_i2c_read` / `pm_i2c_write_read` 三种事务；
- 不用 HAL 的阻塞版本：字节推进全部由 I2C 事件中断完成，模型只做有界等待；
- `timeout == 0` 且事务在途时返回 `PM_ERR_AGAIN`。收到 `I2C_DONE/I2C_ERROR` 或调用 `pm_i2c_abort()` 后可以复用缓冲区；
- 主动取消和阻塞超时都会停止传输，`done` 报告已移动字节数。需要清除卡住的总线时，在主循环显式调用 `pm_i2c_recover_bus()`；
- 实际 SCL 由 `pm_i2c_clock_hz()` 从 CCR 与 PCLK1 反算，不是回显请求值；
- 默认所有硬件错误都返回 `PM_ERR_IO`；`pm_i2c_set_error_counting(&s_i2c, true)` 后，
  AF 返回 `PM_ERR_NACK`，BERR/ARLO/OVR 返回 `PM_ERR_BUS`，计数用 `pm_i2c_get_error_counts` 取；
  开启时计数先清零，`stats.last_error` 与事件 `arg` 仍是原始掩码（契约 §12.7）；
- `pm_i2c_write_read` 的 repeated START 只适用于**寄存器型**器件（写寄存器地址后直接读）；
- **命令触发型**器件（AHT20 等：写一条命令即开始内部转换）必须
  `pm_i2c_write`（STOP 结束）→ `pm_osal_delay_ms()` → `pm_i2c_read`。
  用 `write_read` 会读到上一次结果，并可能带假忙位（板端实测见 `docs/00-contract.md` §12.3）。

完整规则见 [docs/00-contract.md](00-contract.md) 第 12 节。

## ADC（单通道、单次转换）

```c
static pm_adc_t s_adc;

static const pm_adc_cfg_t adc_cfg = {
    .hw_id       = 0u,                    /* ADC1 */
    .channel     = BOARD_ADC_POT,         /* PA5 */
    .sample_time = PM_ADC_SAMPLE_55CYCLES_5,
    .vref_mv     = 3300u,
};

(void)pm_adc_init(&s_adc, &adc_cfg);

uint16_t raw;
uint16_t mv;
if (pm_adc_read(&s_adc, &raw, 10u) == PM_OK) {
    mv = pm_adc_to_mv(&s_adc, raw);       /* raw * 3300 / 4095 */
}

pm_evt_t evt;
while (pm_adc_poll(&s_adc, &evt, NULL, NULL)) {
    /* ADC_DONE（arg = 原始值）/ ADC_ERROR（arg = HAL 错误掩码） */
}
```

- 单通道、单次、软件触发；没有扫描序列和连续模式；
- `timeout > 0` 有界等待，到期停止转换并返回 `PM_ERR_TIMEOUT`；
- `timeout == 0` 启动后返回 `PM_ERR_AGAIN`，结果从 `ADC_DONE` 事件取；
- NTC 分压源阻抗较高，建议 `PM_ADC_SAMPLE_55CYCLES_5` 或更长；
- PA5 与 SPI1_SCK 复用，用 SPI1 前必须先 `pm_adc_deinit`。

完整规则见 [docs/00-contract.md](00-contract.md) 第 13 节。

## ADC 扫描 + DMA（v0.10.0）

```c
static pm_adc_scan_t s_scan;

static const pm_adc_scan_cfg_t scan_cfg = {
    .hw_id       = 0u,                       /* ADC1 */
    .count       = 2u,
    .channels    = { 4u, 5u },               /* PA4=NTC, PA5=pot，按 rank 顺序 */
    .sample_time = PM_ADC_SAMPLE_55CYCLES_5,
    .vref_mv     = 3300u,
};

(void)pm_adc_scan_init(&s_scan, &scan_cfg);
(void)pm_adc_scan_start(&s_scan);            /* DMA 完成后端口回调 hw_done */

uint16_t raw[2];
if (pm_adc_scan_read(&s_scan, raw, 2u) == PM_OK) {
    uint16_t mv = pm_adc_scan_to_mv(&s_scan, raw[0]);
}
```

- 一次扫描按 `channels[]` 顺序转换 `count`（1～4）个通道，端口用连续扫描 + DMA 搬运，
  完成后在 DMA 中断里调 `pm_adc_scan_hw_done()`；模型不阻塞。
- `pm_adc_scan_read()` 在首轮完成前返回 `PM_ERR_AGAIN`，上一轮出错返回 `PM_ERR_IO`，
  `cap < count` 返回 `PM_ERR_PARAM`。
- 与单次模型 `pm_adc` 共享 ADC1。任一模型已打开时，另一模型的初始化返回 `PM_ERR_BUSY`。
- F1 后端使用 ADC1 和 DMA1_Channel1，DMA 以普通模式完成一次序列。

完整规则见 [docs/00-contract.md](00-contract.md) §13.8。

## PWM（定时器比较输出）

```c
static pm_pwm_t s_servo;

static const pm_pwm_cfg_t servo_cfg = {
    .hw_id         = BOARD_PWM_SERVO,     /* PB8, TIM4_CH3 */
    .freq_hz       = 50u,
    .duty_permille = 75u,                 /* 1.5 ms */
};

(void)pm_pwm_init(&s_servo, &servo_cfg);  /* 配置后立即输出 */

/* 舵机常用脉宽接口 */
(void)pm_pwm_set_pulse_us(&s_servo, 1500u);

/* 需要时停/开输出，不改配置 */
(void)pm_pwm_enable(&s_servo, false);
(void)pm_pwm_enable(&s_servo, true);
```

- 占空比用千分比（0～1000），不引入浮点；对外协议是百分数（0～100），由模型侧适配层按
  `pct × 10` / `permille ÷ 10` 换算（契约 §14.1，决策 0018）；
- 时基由端口决定（本板电机 PSC 0 / ARR 3599；舵机早期手写 71/19999，集成后改走 `pm_pwm_timing_compute` 选定 PSC 21 / ARR 65453，板端 §143 裁决保留，均已实测）；
  端口写寄存器前必须用 `pm_pwm_timing_matches()` 在 10‰ 容差内复核，`timing_compute()` 只是可选工具；
- `pm_pwm_set_pulse_us` 按当前频率换算，超过一个周期截断到 1000‰；
- **同一定时器的通道共享周期**：PA0/PA1 同属 TIM2，PB8 是 TIM4 在本板唯一开出的通道。
  兄弟通道已打开且频率不同时，第二个 `init` 返回 `PM_ERR_BUSY`，不会静默改期；
  蜂鸣器走 TIM3 软件音调（见下文"音调 / 循迹 / 编码器"），不占 TIM4，与舵机可同时运行。

完整规则见 [docs/00-contract.md](00-contract.md) 第 14 节。

## 舵机（角度接口，v0.6）

```c
static pm_servo_t s_sg90;

static const pm_servo_cfg_t servo_cfg = {
    .hw_id = BOARD_PWM_SERVO,             /* 仍是一个 PWM 通道 */
    .freq_hz = 50u,
    .range = {
        .angle_min_deg  = PM_SERVO_SG90_ANGLE_MIN,   /* 0   */
        .angle_max_deg  = PM_SERVO_SG90_ANGLE_MAX,   /* 180 */
        .pulse_min_us   = PM_SERVO_SG90_PULSE_MIN_US,/* 500 */
        .pulse_max_us   = PM_SERVO_SG90_PULSE_MAX_US,/* 2500 */
    },
    .start_angle_deg = 90u,               /* 必填：init 立即驱动到这个位置 */
};

(void)pm_servo_init(&s_sg90, &servo_cfg);
(void)pm_servo_set_angle(&s_sg90, 45u);   /* 越界返回 PM_ERR_RANGE，不夹紧 */

uint16_t us;
(void)pm_servo_pulse_from_angle(&servo_cfg.range, 45u, &us);  /* 纯函数，可单测 */
```

- 换 SG90 以外的舵机只改 `range` 四个端点，逻辑不动；
- `freq_hz` 必须容得下 `pulse_max_us`（1 ms 帧装不下 2.5 ms 脉宽时 init 返回 `PM_ERR_RANGE`）；
- 越界不夹紧、不静默改角度，上一次位置保持不变；
- 与 `pm_pwm` 共用定时器仲裁：同一定时器的通道必须同频率。

完整规则见 [docs/00-contract.md](00-contract.md) 第 24 节。

## 软件音调 / 循迹 / 编码器

```c
static pm_tone_t    s_tone;
static pm_track_t   s_track;
static pm_encoder_t s_enc;

/* 蜂鸣器：TIM3 更新中断翻转 PB9，接口只有频率与占空比 */
static const pm_tone_cfg_t tone_cfg = {
    .hw_id = BOARD_TONE_BUZZER, .freq_hz = 2000u, .duty_permille = 500u,
};
(void)pm_tone_init(&s_tone, &tone_cfg);
(void)pm_tone_set(&s_tone, 1000u, 500u);
(void)pm_tone_off(&s_tone);          /* 静音；不是占空比 0 */

/* 循迹：PB14 数字量，active_level 是配置而不是猜测 */
static const pm_track_cfg_t track_cfg = {
    .hw_id = BOARD_TRACK_LEFT, .active_level = PM_GPIO_LEVEL_LOW,
};
(void)pm_track_init(&s_track, &track_cfg);
bool on_line = false;
(void)pm_track_read_raw(&s_track, &on_line);

/* 编码器：PA8/PA9 双沿，计数在 core 里解码；按键是可选能力 */
static const pm_encoder_cfg_t enc_cfg = {
    .hw_id = BOARD_ENCODER_LEFT, .invert = 0u,
    .has_button = 1u,                /* 0（或不写）= 没接按键，查询返回 PM_ERR_DISABLED */
};
(void)pm_encoder_init(&s_enc, &enc_cfg);
int32_t ticks = pm_encoder_count(&s_enc);

bool pressed = false;
if (pm_encoder_button(&s_enc, &pressed) == PM_OK && pressed) {
    /* 按键按下；极性由端口定义（本板 KY-040 低 = 按下） */
}
```

- 音调的 tick 长度、占空比量化是端口实现细节，**不要在应用里依赖**；
- 音调与 PWM 后端按引脚互斥：若板级表另行给 PB9 加回 PWM 通道，两个后端同时 open 时
  后开的返回 `PM_ERR_CONFLICT`（两侧都检查，不依赖调用顺序）；本板默认只有软件音调，
  PB9 没有 PWM 通道；
- 循迹与 SPI2 在 PB14 上互斥，后开的返回 `PM_ERR_CONFLICT`；
- 编码器 `count` 由 ISR 写、主循环读；`pm_encoder_reset()` 不是中断安全的；
- 按键未配置时 `pm_encoder_init` 仍成功，`pm_encoder_button` 返回 `PM_ERR_DISABLED` 且
  `*pressed = false`——"没装"不是故障；本板按键在 PB15，与 SPI2_MOSI 复用，不能同时用；
- 三者都走定时器/引脚仲裁，规则见契约 §17–§20。

## 继电器

`relay_pin` 来自应用的板级 GPIO 表。先确认继电器的有效电平，下面使用高电平吸合。

```c
#include "pm_relay.h"
#include "pm_osal.h"

pm_err_t relay_pulse(pm_gpio_pin_t relay_pin)
{
    pm_relay_t relay = {0};
    const pm_relay_cfg_t cfg = {
        .pin = relay_pin, .active_level = PM_RELAY_ACTIVE_HIGH,
    };
    pm_err_t rc = pm_relay_init(&relay, &cfg);

    if (rc == PM_OK) {
        rc = pm_relay_on(&relay);
        if (rc == PM_OK) {
            pm_osal_delay_ms(100u);
            rc = pm_relay_off(&relay);
        }
        (void)pm_relay_deinit(&relay);
    }
    return rc;
}
```

## DRV8833 电机

先用 `pm_pwm_init()` 打开 `BOARD_PWM_MOTOR_A` 和 `BOARD_PWM_MOTOR_B`，两路使用同一频率。下面的函数接收这两个 PWM 对象。

```c
#include "pm_motor.h"

pm_err_t motor_start(pm_motor_t *motor, pm_pwm_t *a, pm_pwm_t *b)
{
    const pm_motor_cfg_t cfg = { .in1 = a, .in2 = b };
    pm_err_t rc = pm_motor_init(motor, &cfg);

    if (rc == PM_OK) {
        rc = pm_motor_set(motor, 250u, PM_MOTOR_DIR_FORWARD);
        if (rc != PM_OK) {
            (void)pm_motor_deinit(motor);
        }
    }
    return rc;
}
```

结束时先调用 `pm_motor_deinit()`，再关闭相应的 PWM 通道。

## RTC / BKP（v0.9.0）

```c
static pm_rtc_t s_rtc;
static pm_bkp_t s_bkp;

/* 2026-01-01 00:00:00, seconds since 2000-01-01. Used only on a cold
 * backup domain; a running RTC keeps its own counter. */
static const pm_rtc_cfg_t rtc_cfg = {
    .hw_id = 0u, .fallback_epoch = 821260800u,
};
static const pm_bkp_cfg_t bkp_cfg = { .hw_id = 0u, .count = 10u };

(void)pm_bkp_init(&s_bkp, &bkp_cfg);
(void)pm_rtc_init(&s_rtc, &rtc_cfg);

uint32_t epoch;
if (pm_rtc_now(&s_rtc, &epoch) == PM_OK) {
    pm_datetime_t dt;
    pm_time_from_epoch(epoch, &dt);      /* pure, host-testable */
}

uint16_t saved;
(void)pm_bkp_read(&s_bkp, 0u, &saved);
(void)pm_bkp_write(&s_bkp, 0u, 0x1234u);
```

- RTC 的时钟源是 LSE 32.768 kHz；`open()` 使用运行中的 HAL 毫秒时基等待 `LSERDY`，`LSE_STARTUP_TIMEOUT` 默认 5000 ms，超时返回 `PM_ERR_IO`，
  不会把核心时钟拖回 HSI；
- 冷备份域（`was_running == false`）由 core 写入 `fallback_epoch`，热启动保留原计数；
- `pm_rtc_now()` 返回秒；日历换算用 `pm_time_from_epoch()`，不引入浮点；
- BKP 的 10 个 16 位寄存器掉电保持；写入前 `open()` 已打开备份域写保护；
- 两者都未上板验证（只有主机 mock），见「不能做什么」表。

---
