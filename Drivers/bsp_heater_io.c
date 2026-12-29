/* ============================================================================
 * 模块名称：功率与声光输出驱动实现（Drivers/bsp_heater_io.c）
 * 模块职责：
 *   - 上电立即写低电平后再设推挽输出，配合 PD0 TIM16 PWM 变频实现 E01~E06 差异化报警音
 * ============================================================================ */
#include "bsp_heater_io.h"
#include "bsp_port.h"

#if DY_BUZZER_PASSIVE
static TIM_HandleTypeDef s_htim16;
static uint16_t          s_cur_freq_hz = 0U;
#endif

void bsp_heater_io_init(void)
{
    GPIO_InitTypeDef gi = {0};

    /* 1. 先全部写低电平，再切为推挽输出，确保上电瞬间不误触发 SSR 和接触器 */
    HAL_GPIO_WritePin(DY_PIN_SSR_PORT, DY_PIN_SSR_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(DY_PIN_CONT_PORT, DY_PIN_CONT_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(DY_PIN_LAMP_G_PORT, DY_PIN_LAMP_G_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(DY_PIN_LAMP_Y_PORT, DY_PIN_LAMP_Y_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(DY_PIN_LAMP_R_PORT, DY_PIN_LAMP_R_PIN, GPIO_PIN_RESET);

    gi.Pin   = DY_PIN_SSR_PIN | DY_PIN_CONT_PIN |
               DY_PIN_LAMP_G_PIN | DY_PIN_LAMP_Y_PIN | DY_PIN_LAMP_R_PIN;
    gi.Mode  = GPIO_MODE_OUTPUT_PP;
    gi.Pull  = GPIO_NOPULL;
    gi.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &gi);

    /* 2. 蜂鸣器输出初始化（PD0, LQFP48 Pin 38） */
    __HAL_RCC_GPIOD_CLK_ENABLE();

#if DY_BUZZER_PASSIVE
    {
        TIM_OC_InitTypeDef oc = {0};
        uint32_t period_us = (DY_BUZZER_FREQ_HZ > 0U) ? (1000000UL / DY_BUZZER_FREQ_HZ) : 370UL;
        if (period_us < 20UL) {
            period_us = 20UL;
        }

        __HAL_RCC_TIM16_CLK_ENABLE();

        gi.Pin       = DY_PIN_BUZZER_PIN;
        gi.Mode      = GPIO_MODE_AF_PP;
        gi.Pull      = GPIO_PULLDOWN;
        gi.Speed     = GPIO_SPEED_FREQ_LOW;
        gi.Alternate = GPIO_AF2_TIM16;
        HAL_GPIO_Init(DY_PIN_BUZZER_PORT, &gi);

        /* 64 MHz / (63 + 1) = 1 MHz 计数时钟 */
        s_htim16.Instance               = TIM16;
        s_htim16.Init.Prescaler         = 63U;
        s_htim16.Init.CounterMode       = TIM_COUNTERMODE_UP;
        s_htim16.Init.Period            = period_us - 1UL;
        s_htim16.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
        s_htim16.Init.RepetitionCounter = 0U;
        s_htim16.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
        (void)HAL_TIM_PWM_Init(&s_htim16);

        oc.OCMode       = TIM_OCMODE_PWM1;
        oc.Pulse        = 0U; /* 上电占空比为 0，稳态低电平静音 */
        oc.OCPolarity   = TIM_OCPOLARITY_HIGH;
        oc.OCNPolarity  = TIM_OCNPOLARITY_HIGH;
        oc.OCFastMode   = TIM_OCFAST_DISABLE;
        oc.OCIdleState  = TIM_OCIDLESTATE_RESET;
        oc.OCNIdleState = TIM_OCNIDLESTATE_RESET;
        (void)HAL_TIM_PWM_ConfigChannel(&s_htim16, &oc, TIM_CHANNEL_1);
        (void)HAL_TIM_PWM_Start(&s_htim16, TIM_CHANNEL_1);
        s_cur_freq_hz = DY_BUZZER_FREQ_HZ;
    }
#else
    HAL_GPIO_WritePin(DY_PIN_BUZZER_PORT, DY_PIN_BUZZER_PIN, GPIO_PIN_RESET);
    gi.Pin   = DY_PIN_BUZZER_PIN;
    gi.Mode  = GPIO_MODE_OUTPUT_PP;
    gi.Pull  = GPIO_NOPULL;
    gi.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(DY_PIN_BUZZER_PORT, &gi);
#endif
}

void dy_port_set_ssr(uint8_t on)
{
    if (on) {
        DY_PIN_SSR_PORT->BSRR = DY_PIN_SSR_PIN;
    } else {
        DY_PIN_SSR_PORT->BRR = DY_PIN_SSR_PIN;
    }
}

void dy_port_set_contactor(uint8_t on)
{
    if (on) {
        DY_PIN_CONT_PORT->BSRR = DY_PIN_CONT_PIN;
    } else {
        DY_PIN_CONT_PORT->BRR = DY_PIN_CONT_PIN;
    }
}

void dy_port_set_lamps(uint8_t green, uint8_t yellow, uint8_t red)
{
    HAL_GPIO_WritePin(DY_PIN_LAMP_G_PORT, DY_PIN_LAMP_G_PIN, green  ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(DY_PIN_LAMP_Y_PORT, DY_PIN_LAMP_Y_PIN, yellow ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(DY_PIN_LAMP_R_PORT, DY_PIN_LAMP_R_PIN, red    ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void dy_port_set_buzzer_tone(uint16_t freq_hz, uint8_t vol_pct)
{
#if DY_BUZZER_PASSIVE
    /* 非线性听感音量映射 (千分比占空比: 0 -> 0%, 100 -> 50% 最大基波响度) */
    static const uint16_t VOL_DUTY_PERMILLE[11] = {
        0U, 10U, 20U, 40U, 70U, 110U, 160U, 230U, 320U, 410U, 500U
    };
    uint32_t period_us;
    uint32_t ccr;
    uint32_t duty_pm;

    if (freq_hz == 0U || vol_pct == 0U) {
        __HAL_TIM_SET_COMPARE(&s_htim16, TIM_CHANNEL_1, 0UL);
        return;
    }
    if (freq_hz < 500U) { freq_hz = 500U; }
    if (freq_hz > 6000U) { freq_hz = 6000U; }
    if (vol_pct > 100U) { vol_pct = 100U; }

    period_us = 1000000UL / (uint32_t)freq_hz;
    if (period_us < 100UL) {
        period_us = 100UL;
    }

    {
        uint8_t i = (uint8_t)(vol_pct / 10U);
        uint8_t rem = (uint8_t)(vol_pct % 10U);
        if (i >= 10U) {
            duty_pm = VOL_DUTY_PERMILLE[10];
        } else {
            duty_pm = VOL_DUTY_PERMILLE[i] +
                      ((uint32_t)(VOL_DUTY_PERMILLE[i + 1U] - VOL_DUTY_PERMILLE[i]) * rem) / 10UL;
        }
    }

    ccr = (period_us * duty_pm) / 1000UL;
    if (ccr == 0UL) {
        ccr = 1UL;
    }

    if (freq_hz != s_cur_freq_hz) {
        /* 已开启 ARPE 预装载，新 ARR 在下一更新事件平滑生效，避免切换高频时产生 65 ms 过流毛刺 */
        __HAL_TIM_SET_AUTORELOAD(&s_htim16, period_us - 1UL);
        s_cur_freq_hz = freq_hz;
    }
    __HAL_TIM_SET_COMPARE(&s_htim16, TIM_CHANNEL_1, ccr);
#else
    HAL_GPIO_WritePin(DY_PIN_BUZZER_PORT, DY_PIN_BUZZER_PIN,
                      (freq_hz > 0U && vol_pct > 0U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
#endif
}
