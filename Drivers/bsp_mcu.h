#ifndef BSP_MCU_H
#define BSP_MCU_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * 模块名称：单片机核心与看门狗驱动接口（Drivers/bsp_mcu.h）
 * 模块职责：
 *   - 配置 64 MHz 内部 HSI+PLL 主频（无需外接晶振）、使能 GPIOA~D 时钟
 *   - 启动 2 秒独立看门狗（IWDG），并提供 1 ms SysTick 节拍与 HardFault 紧急断电钩子
 * ============================================================================ */

void bsp_mcu_init(void);
void bsp_mcu_wdg_init(void);
void bsp_mcu_wdg_feed(void);

/* Cortex-M0+ 系统中断服务函数 */
void NMI_Handler(void);
void HardFault_Handler(void);
void SVC_Handler(void);
void PendSV_Handler(void);
void SysTick_Handler(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_MCU_H */
