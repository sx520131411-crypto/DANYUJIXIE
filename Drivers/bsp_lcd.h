#ifndef BSP_LCD_H
#define BSP_LCD_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * 模块名称：3.4/3.5 寸 480x320 SPI 彩屏驱动接口（Drivers/bsp_lcd.h）
 * 模块职责：
 *   - 封装 SPI1 初始化、屏幕复位与寄存器初始化序列、20 kHz 背光 PWM(PA8 TIM1_CH1)
 *   - 向 App/app_gfx.c 提供 dy_port_lcd_set_window() 与 dy_port_lcd_push_pixels()
 * 常见修改点：
 *   - 换屏型号(ST7796S/ILI9488/ILI9486) 或屏幕倒置/反色：直接改 Drivers/bsp_pins.h
 * ============================================================================ */

void bsp_lcd_init(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_LCD_H */
