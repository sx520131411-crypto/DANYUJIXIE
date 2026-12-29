#include "stm32g0xx_hal.h"
#include "bsp_mcu.h"
#include "bsp_pins.h"
#include "bsp_port.h"
#include "bsp_heater_io.h"
#include "app_ctrl.h"

/* ============================================================================
 * 模块名称：STM32G0 核心初始化、SysTick 1ms 节拍与异常保护（Drivers/bsp_mcu.c）
 * 安全注意：
 *   - SysTick_Handler 每 1 ms 调用 dy_ctrl_isr_1ms()：一旦主循环卡死超 1 秒，
 *     在中断内强行拉低 SSR 与主接触器允许引脚；HardFault/NMI 触发寄存器级瞬断。
 * ============================================================================ */

static IWDG_HandleTypeDef s_hiwdg;

void bsp_mcu_init(void)
{
    RCC_OscInitTypeDef osc = {0};
    RCC_ClkInitTypeDef clk = {0};

    /* 先开启 GPIOA / GPIOB / GPIOC / GPIOD 时钟，避免 HAL_Init 开启 SysTick 后中断访问未使能的 GPIO */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();

    HAL_Init();
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    __HAL_RCC_PWR_CLK_ENABLE();
    (void)HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1);

    /* 内部 HSI 16 MHz -> PLL (/1 * 8 / 2) = 64 MHz 系统主频 */
    osc.OscillatorType      = RCC_OSCILLATORTYPE_HSI | RCC_OSCILLATORTYPE_LSI;
    osc.HSIState            = RCC_HSI_ON;
    osc.HSIDiv              = RCC_HSI_DIV1;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.LSIState            = RCC_LSI_ON;
    osc.PLL.PLLState        = RCC_PLL_ON;
    osc.PLL.PLLSource       = RCC_PLLSOURCE_HSI;
    osc.PLL.PLLM            = RCC_PLLM_DIV1;
    osc.PLL.PLLN            = 8U;
    osc.PLL.PLLP            = RCC_PLLP_DIV2;
    osc.PLL.PLLR            = RCC_PLLR_DIV2;
    (void)HAL_RCC_OscConfig(&osc);

    clk.ClockType      = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1;
    clk.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider  = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV1;
    (void)HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_2);
}

void bsp_mcu_wdg_init(void)
{
    /* LSI ~32 kHz / 32 = 1 kHz，重装值 2000 -> 约 2.0 秒超时自动复位 */
    s_hiwdg.Instance       = IWDG;
    s_hiwdg.Init.Prescaler = IWDG_PRESCALER_32;
    s_hiwdg.Init.Reload    = 2000U;
    s_hiwdg.Init.Window    = IWDG_WINDOW_DISABLE;
    (void)HAL_IWDG_Init(&s_hiwdg);
}

void bsp_mcu_wdg_feed(void)
{
    if (s_hiwdg.Instance == IWDG) {
        (void)HAL_IWDG_Refresh(&s_hiwdg);
    }
}

uint32_t dy_port_millis(void)
{
    return HAL_GetTick();
}

void dy_port_delay_ms(uint32_t ms)
{
    HAL_Delay(ms);
}

void dy_port_wdg_init(void)
{
    bsp_mcu_wdg_init();
}

void dy_port_wdg_feed(void)
{
    bsp_mcu_wdg_feed();
}

/* ---------------- Cortex-M0+ 中断处理 ---------------- */

__attribute__((used)) void NMI_Handler(void)
{
    bsp_heater_io_emergency_off();
    if (s_hiwdg.Instance != IWDG) {
        NVIC_SystemReset();
    }
    while (1) {
    }
}

__attribute__((used)) void HardFault_Handler(void)
{
    bsp_heater_io_emergency_off();
    if (s_hiwdg.Instance != IWDG) {
        NVIC_SystemReset();
    }
    while (1) {
    }
}

__attribute__((used)) void SVC_Handler(void)
{
}

__attribute__((used)) void PendSV_Handler(void)
{
}

__attribute__((used)) void SysTick_Handler(void)
{
    HAL_IncTick();
    dy_ctrl_isr_1ms();
}
