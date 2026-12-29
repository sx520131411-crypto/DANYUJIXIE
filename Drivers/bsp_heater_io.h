#ifndef BSP_HEATER_IO_H
#define BSP_HEATER_IO_H

#include "stm32g0xx_hal.h"
#include "bsp_pins.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * 模块名称：加热功率与声光输出驱动接口（Drivers/bsp_heater_io.h）
 * 模块职责：
 *   - 控制 PA6 固态继电器(SSR)、PA9 主接触器允许继电器、PA10/11/12 绿黄红三色灯
 *   - 使用 PD0 (TIM16_CH1) 输出变频占空比 PWM 驱动 5V 5W 无源蜂鸣器实现音量与音调调节
 * 安全注意：外围均接 AO3400 NMOS + 10k 下拉电阻，保证单片机复位期间不误触发负载
 * ============================================================================ */

void bsp_heater_io_init(void);

/* 紧急断电：供 HardFault / NMI 直接寄存器级关断 SSR、主接触器与蜂鸣器 */
static inline void bsp_heater_io_emergency_off(void)
{
    DY_PIN_SSR_PORT->BRR  = DY_PIN_SSR_PIN;
    DY_PIN_CONT_PORT->BRR = DY_PIN_CONT_PIN;
#if DY_BUZZER_PASSIVE
    if ((RCC->APBENR2 & RCC_APBENR2_TIM16EN) != 0UL) {
        TIM16->CCR1 = 0U;
    }
#else
    DY_PIN_BUZZER_PORT->BRR = DY_PIN_BUZZER_PIN;
#endif
}

#ifdef __cplusplus
}
#endif

#endif /* BSP_HEATER_IO_H */
