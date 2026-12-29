#ifndef BSP_PINS_H
#define BSP_PINS_H

#include <stdint.h>

/* ============================================================================
 * 模块名称：硬件总配置与 24 引脚定义表（Drivers/bsp_pins.h）
 * 模块职责：
 *   1. 集中管理芯片型号宏、屏幕驱动(ST7796S/ILI9488/ILI9486)、方向与 SPI 分频。
 *   2. 集中管理 EC11 脉冲数、开关量有效电平、蜂鸣器谐振频率及顶部 6 KB NVM 页地址。
 *   3. 定义全部已分配外设引脚及 MAX31855 32 位 SPI 帧解码器。
 * 常见修改点：
 *   - 平时换屏幕驱动/调屏幕旋转/反色/调编码器手感，只需改本文件前 65 行的宏定义！
 * ============================================================================ */

/* --- 1. 单片机型号选择（二选一，默认 STM32G070CBT6） --- */
#if !defined(DY_MCU_STM32G070CB) && !defined(DY_MCU_STM32G030C8)
#define DY_MCU_STM32G070CB        1
#endif

/* --- 2. 屏幕驱动芯片选择（默认 ST7796S，480x320 横屏 4 线 SPI） --- */
#define DY_LCD_ST7796S            1
#define DY_LCD_ILI9488            2
#define DY_LCD_ILI9486            3

#ifndef DY_LCD_DRIVER
#define DY_LCD_DRIVER             DY_LCD_ST7796S
#endif

/* 屏幕方向与反色微调（装机后若上下颠倒改 0xE8U；黑底变白底将 INVERT 改 1） */
#ifndef DY_LCD_MADCTL
#define DY_LCD_MADCTL             0x28U
#endif
#ifndef DY_LCD_INVERT
#define DY_LCD_INVERT             0
#endif

/* SPI1 屏幕时钟分频（64MHz 下: 4=16MHz 稳妥默认，2=32MHz 高速） */
#ifndef DY_LCD_SPI_PRESCALER_DIV
#define DY_LCD_SPI_PRESCALER_DIV  4U
#endif

/* --- 3. EC11 旋转编码器每卡位脉冲数（转一格跳两格就改成 2） --- */
#ifndef DY_ENC_COUNTS_PER_DETENT
#define DY_ENC_COUNTS_PER_DETENT  4
#endif
#define DY_ENC_LONG_PRESS_MS      700U

/* --- 4. 开关量有效电平（炉门/急停/独立超温默认接常闭触点到地，断开变高电平触发） --- */
#ifndef DY_DOOR_OPEN_LEVEL
#define DY_DOOR_OPEN_LEVEL        1U
#endif
#ifndef DY_ESTOP_ACTIVE_LEVEL
#define DY_ESTOP_ACTIVE_LEVEL     1U
#endif
#ifndef DY_OVP_ACTIVE_LEVEL
#define DY_OVP_ACTIVE_LEVEL       1U
#endif

/* --- 5. 蜂鸣器与背光调光模式 --- */
#ifndef DY_BUZZER_PASSIVE
#define DY_BUZZER_PASSIVE         1     /* 1=无源蜂鸣器变频/调音 PWM，0=有源开关电平 */
#endif
#ifndef DY_BUZZER_FREQ_HZ
#define DY_BUZZER_FREQ_HZ         2700U /* 默认谐振频率 (Hz) */
#endif
#ifndef DY_LCD_BL_PWM_EN
#define DY_LCD_BL_PWM_EN          1     /* 1=PA8 TIM1_CH1 20kHz PWM 调光，0=普通开关 */
#endif

/* ============================================================================
 * Flash 存储区与字库模式（根据所选芯片自动匹配）
 * ============================================================================ */
#if defined(DY_MCU_STM32G030C8) && DY_MCU_STM32G030C8
#define DY_MCU_NAME               "STM32G030C8T6"
#define DY_FLASH_SIZE_BYTES       (64UL * 1024UL)
#define DY_SRAM_SIZE_BYTES        (8UL * 1024UL)
#define DY_FLASH_PAGE_SIZE        2048UL
#define DY_NVM_LEARN_PAGE         29U
#define DY_NVM_SETTINGS_PAGE      30U
#define DY_NVM_SNAPSHOT_PAGE      31U
#define DY_NVM_LEARN_ADDR         0x0800E800UL
#define DY_NVM_SETTINGS_ADDR      0x0800F000UL
#define DY_NVM_SNAPSHOT_ADDR      0x0800F800UL
#ifndef DY_FONT_COMPACT
#define DY_FONT_COMPACT           1
#endif
#else
#define DY_MCU_NAME               "STM32G070CBT6"
#define DY_FLASH_SIZE_BYTES       (128UL * 1024UL)
#define DY_SRAM_SIZE_BYTES        (36UL * 1024UL)
#define DY_FLASH_PAGE_SIZE        2048UL
#define DY_NVM_LEARN_PAGE         61U
#define DY_NVM_SETTINGS_PAGE      62U
#define DY_NVM_SNAPSHOT_PAGE      63U
#define DY_NVM_LEARN_ADDR         0x0801E800UL
#define DY_NVM_SETTINGS_ADDR      0x0801F000UL
#define DY_NVM_SNAPSHOT_ADDR      0x0801F800UL
#ifndef DY_FONT_COMPACT
#define DY_FONT_COMPACT           0
#endif
#endif

#define DY_LCD_W                  480U
#define DY_LCD_H                  320U
#define DY_LCD_ROTATION           1U

/* ============================================================================
 * 24 引脚硬件分配表（STM32G070CBT6 / STM32G030C8T6 LQFP48）
 * ============================================================================ */

/* --- 屏幕 SPI1（仅发送主机，AF0） --- */
#define DY_PIN_LCD_CS_PORT        GPIOA
#define DY_PIN_LCD_CS_PIN         GPIO_PIN_4
#define DY_PIN_LCD_SCK_PORT       GPIOA
#define DY_PIN_LCD_SCK_PIN        GPIO_PIN_5    /* SPI1_SCK  : GPIO_AF0_SPI1 */
#define DY_PIN_LCD_MOSI_PORT      GPIOA
#define DY_PIN_LCD_MOSI_PIN       GPIO_PIN_7    /* SPI1_MOSI : GPIO_AF0_SPI1 */
#define DY_PIN_LCD_DC_PORT        GPIOB
#define DY_PIN_LCD_DC_PIN         GPIO_PIN_0
#define DY_PIN_LCD_RST_PORT       GPIOB
#define DY_PIN_LCD_RST_PIN        GPIO_PIN_1
#define DY_PIN_LCD_BL_PORT        GPIOA
#define DY_PIN_LCD_BL_PIN         GPIO_PIN_8    /* 屏幕背光 PWM: TIM1_CH1 (AF2, 20 kHz, LQFP48 Pin 28) */

/* --- 双路 MAX31855 热电偶 SPI2（Mode 0，2 MHz，AF0） --- */
#define DY_PIN_TC_SCK_PORT        GPIOB
#define DY_PIN_TC_SCK_PIN         GPIO_PIN_13   /* SPI2_SCK  : GPIO_AF0_SPI2 */
#define DY_PIN_TC_MISO_PORT       GPIOB
#define DY_PIN_TC_MISO_PIN        GPIO_PIN_14   /* SPI2_MISO : GPIO_AF0_SPI2 */
#define DY_PIN_TC1_CS_PORT        GPIOB
#define DY_PIN_TC1_CS_PIN         GPIO_PIN_12   /* 主控温热电偶 */
#define DY_PIN_TC2_CS_PORT        GPIOB
#define DY_PIN_TC2_CS_PIN         GPIO_PIN_11   /* 独立监视热电偶（可选） */

/* --- EC11 编码器（TIM3 正交编码器模式 AF1 + 按键输入） --- */
#define DY_PIN_ENC_A_PORT         GPIOB
#define DY_PIN_ENC_A_PIN          GPIO_PIN_4    /* TIM3_CH1  : GPIO_AF1_TIM3 */
#define DY_PIN_ENC_B_PORT         GPIOB
#define DY_PIN_ENC_B_PIN          GPIO_PIN_5    /* TIM3_CH2  : GPIO_AF1_TIM3 */
#define DY_PIN_ENC_SW_PORT        GPIOB
#define DY_PIN_ENC_SW_PIN         GPIO_PIN_3    /* 内部上拉，按下为低 */

/* --- 按键与安全联锁输入（内部上拉，20 ms 去抖） --- */
#define DY_PIN_BTN_START_PORT     GPIOB
#define DY_PIN_BTN_START_PIN      GPIO_PIN_6    /* 启动键：常开接 GND */
#define DY_PIN_BTN_STOP_PORT      GPIOB
#define DY_PIN_BTN_STOP_PIN       GPIO_PIN_7    /* 停止键：常开接 GND */
#define DY_PIN_DOOR_PORT          GPIOB
#define DY_PIN_DOOR_PIN           GPIO_PIN_10   /* 炉门开关：常闭接 GND */
#define DY_PIN_ESTOP_PORT         GPIOC
#define DY_PIN_ESTOP_PIN          GPIO_PIN_7    /* 急停反馈：常闭接 GND */
#define DY_PIN_OVP_PORT           GPIOB
#define DY_PIN_OVP_PIN            GPIO_PIN_15   /* 独立超温表反馈：常闭接 GND */

/* --- 功率与指示输出（上电默认写低，外部需加 10k 下拉电阻） --- */
#define DY_PIN_SSR_PORT           GPIOA
#define DY_PIN_SSR_PIN            GPIO_PIN_6    /* 经三极管/MOS 驱动 >=40A DA 型固态继电器 */
#define DY_PIN_CONT_PORT          GPIOA
#define DY_PIN_CONT_PIN           GPIO_PIN_9    /* 主接触器允许（硬件串急停/炉门/超温） */
#define DY_PIN_LAMP_G_PORT        GPIOA
#define DY_PIN_LAMP_G_PIN         GPIO_PIN_10   /* 绿灯 */
#define DY_PIN_LAMP_Y_PORT        GPIOA
#define DY_PIN_LAMP_Y_PIN         GPIO_PIN_11   /* 黄灯 */
#define DY_PIN_LAMP_R_PORT        GPIOA
#define DY_PIN_LAMP_R_PIN         GPIO_PIN_12   /* 红灯 */
#define DY_PIN_BUZZER_PORT        GPIOD
#define DY_PIN_BUZZER_PIN         GPIO_PIN_0    /* 无源蜂鸣器 PWM: TIM16_CH1 (AF2, LQFP48 Pin 38) */

/* --- 预留引脚 ---
 * PA0  : 电流互感器 ADC
 * PA1  : 散热器 NTC ADC
 * PA2  : USART2_TX (GPIO_AF1_USART2)
 * PA3  : USART2_RX (GPIO_AF1_USART2)
 * PA13 : SWDIO 下载口
 * PA14 : SWCLK 下载口
 */

/* ============================================================================
 * 加热回路参数与控制节拍
 * ============================================================================ */
#define DY_HEATER_VOLT_V          220U
#define DY_HEATER_POWER_W         3000U
#define DY_HEATER_CURR_DA         136U  /* 13.6 A（0.1 A 单位） */

#define DY_SSR_WINDOW_MS          2000U /* 2 秒调功周期 */
#define DY_SSR_STEP_MS            20U   /* 20 ms 过零一档（50 Hz 市电 1 周期） */
#define DY_TC_SAMPLE_MS           250U  /* 热电偶 4 Hz 采样 */
#define DY_PID_PERIOD_MS          1000U /* PID 1 Hz 计算 */
#define DY_MAIN_STALL_MS          1000U /* 主循环卡死超 1 秒中断强断输出 */
#define DY_CONT_SSR_DELAY_MS      100U  /* 主接触器吸合后延时 100 ms 再允许 SSR 导通，避免触点带载闭合拉弧 */
#define DY_SSR_OFF_CONT_DELAY_MS  30U   /* 正常关断先拉低 SSR 并延时 30 ms（>=1.5 个 50Hz 周期）再断接触器，避免带载分断拉弧 */
#define DY_INPUT_POLL_MS          5U
#define DY_DEBOUNCE_MS            20U

/* ============================================================================
 * MAX31855 32 位数据帧解码器
 * ============================================================================ */
#define DY_TC_FAULT_ANY           0x01U /* Bit 16: 任意故障 */
#define DY_TC_FAULT_OC            0x02U /* Bit 0 : 热电偶开路 */
#define DY_TC_FAULT_SCG           0x04U /* Bit 1 : 对地短路 */
#define DY_TC_FAULT_SCV           0x08U /* Bit 2 : 对 VCC 短路 */
#define DY_TC_FAULT_BUS           0x10U /* 总线全 0 或全 1 */
#define DY_TC_FAULT_RSV           0x20U /* 保留位 D17/D3 异常或冷端超规格范围 */

typedef struct {
    int16_t temp_q4;     /* 热电偶温度，单位 0.25 ℃ */
    int16_t cj_q16;      /* 冷端温度，单位 0.0625 ℃ */
    uint8_t fault_flags; /* 故障位掩码 */
    uint8_t valid;       /* 1=有效，0=故障 */
} dy_tc_reading_t;

static inline uint8_t dy_max31855_decode(uint32_t raw, dy_tc_reading_t *out)
{
    uint32_t tc_u;
    uint32_t cj_u;
    uint8_t flags = 0U;

    if (!out) {
        return 0U;
    }

    if (raw == 0x00000000UL || raw == 0xFFFFFFFFUL) {
        out->temp_q4 = 0;
        out->cj_q16 = 0;
        out->fault_flags = DY_TC_FAULT_BUS;
        out->valid = 0U;
        return 0U;
    }

    if ((raw & (1UL << 16)) != 0UL) {
        flags |= DY_TC_FAULT_ANY;
    }
    if ((raw & ((1UL << 17) | (1UL << 3))) != 0UL) {
        flags |= DY_TC_FAULT_RSV;
    }
    if ((raw & 0x01UL) != 0UL) {
        flags |= DY_TC_FAULT_OC;
    }
    if ((raw & 0x02UL) != 0UL) {
        flags |= DY_TC_FAULT_SCG;
    }
    if ((raw & 0x04UL) != 0UL) {
        flags |= DY_TC_FAULT_SCV;
    }

    tc_u = (raw >> 18) & 0x3FFFUL;
    if ((tc_u & 0x2000UL) != 0UL) {
        tc_u |= 0xC000UL;
    }
    out->temp_q4 = (int16_t)(uint16_t)tc_u;

    cj_u = (raw >> 4) & 0x0FFFUL;
    if ((cj_u & 0x0800UL) != 0UL) {
        cj_u |= 0xF000UL;
    }
    out->cj_q16 = (int16_t)(uint16_t)cj_u;

    if (out->cj_q16 < (int16_t)(-55 * 16) || out->cj_q16 > (int16_t)(125 * 16)) {
        flags |= DY_TC_FAULT_RSV;
    }

    out->fault_flags = flags;
    out->valid = (flags == 0U) ? 1U : 0U;
    return out->valid;
}

#endif /* BSP_PINS_H */
