#ifndef APP_GFX_H
#define APP_GFX_H

/* ============================================================================
 * 模块名称：无帧缓冲 2D 图形绘制引擎（App/app_gfx.h）
 * 模块职责：
 *   1. 使用单块 1.9 KB 行缓冲完成 480x320 RGB565 彩色界面绘制，适配 36 KB RAM 限制。
 *   2. 提供抗锯齿圆角矩形/圆形/汉字渲染、Sinumerik 风格环形炉温表、双线趋势曲线图。
 * 常见修改点：
 *   - 修改整套界面配色主题：修改本文件 DY_COL_* 宏定义即可
 *   - 如界面新增文字，必须重新运行 tools/gen_font.py 生成 Assets/font_data.c
 * ============================================================================ */

#include <stdint.h>
#include "font_data.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DY_RGB565(r, g, b) \
    ((uint16_t)((((uint16_t)(r) & 0xF8U) << 8) | \
                (((uint16_t)(g) & 0xFCU) << 3) | \
                (((uint16_t)(b) & 0xF8U) >> 3)))

/* Sinumerik Dark Theme RGB565 Palette (matches danyu_hmi_v8.html) */
#define DY_COL_BG         DY_RGB565(0x0D, 0x12, 0x17)
#define DY_COL_HD_TOP     DY_RGB565(0x1B, 0x23, 0x2C)
#define DY_COL_HD_BOT     DY_RGB565(0x14, 0x1B, 0x22)
#define DY_COL_FT_BG      DY_RGB565(0x10, 0x16, 0x1C)
#define DY_COL_PANEL      DY_RGB565(0x14, 0x1C, 0x24)
#define DY_COL_PANEL_SUB  DY_RGB565(0x0F, 0x15, 0x1B)
#define DY_COL_CARD       DY_RGB565(0x12, 0x1A, 0x21)
#define DY_COL_INPUT      DY_RGB565(0x08, 0x0C, 0x10)
#define DY_COL_BORDER     DY_RGB565(0x26, 0x31, 0x3D)
#define DY_COL_BORDER_LT  DY_RGB565(0x2A, 0x37, 0x44)
#define DY_COL_SEL_BG     DY_RGB565(0x16, 0x22, 0x2B)
#define DY_COL_ED_BG      DY_RGB565(0x1A, 0x14, 0x05)
#define DY_COL_CYAN       DY_RGB565(0x14, 0xC8, 0xC8)
#define DY_COL_CYAN_DARK  DY_RGB565(0x0F, 0x3A, 0x40)
#define DY_COL_CYAN_BTN   DY_RGB565(0x12, 0x30, 0x3A)
#define DY_COL_CYAN_BD    DY_RGB565(0x14, 0x80, 0x8A)
#define DY_COL_CYAN_FILL  DY_RGB565(0x0E, 0x3B, 0x41)
#define DY_COL_AMBER      DY_RGB565(0xFF, 0xB0, 0x20)
#define DY_COL_ORANGE     DY_RGB565(0xFF, 0x8A, 0x3D)
#define DY_COL_GREEN      DY_RGB565(0x3D, 0xDC, 0x84)
#define DY_COL_GREEN_DK   DY_RGB565(0x12, 0x38, 0x2A)
#define DY_COL_GREEN_KEY  DY_RGB565(0x1D, 0x6B, 0x3F)
#define DY_COL_YELLOW     DY_RGB565(0xFF, 0xD4, 0x3B)
#define DY_COL_YELLOW_DK  DY_RGB565(0x47, 0x3A, 0x0A)
#define DY_COL_RED        DY_RGB565(0xFF, 0x4D, 0x4F)
#define DY_COL_RED_LIGHT  DY_RGB565(0xFF, 0x6B, 0x6B)
#define DY_COL_RED_PINK   DY_RGB565(0xFF, 0x9B, 0x9B)
#define DY_COL_RED_DK     DY_RGB565(0x4A, 0x12, 0x16)
#define DY_COL_RED_KEY    DY_RGB565(0x8F, 0x2A, 0x2E)
#define DY_COL_RED_ALERT  DY_RGB565(0x1C, 0x0B, 0x0D)
#define DY_COL_TEXT       DY_RGB565(0xE6, 0xED, 0xF3)
#define DY_COL_SUBTEXT    DY_RGB565(0xAA, 0xB7, 0xC4)
#define DY_COL_MUTED      DY_RGB565(0x7E, 0x8C, 0x9A)
#define DY_COL_TRACK      DY_RGB565(0x1D, 0x28, 0x33)
#define DY_COL_GRID       DY_RGB565(0x18, 0x22, 0x2C)
#define DY_COL_MUTED_DOT  DY_RGB565(0x3D, 0x4A, 0x57)
#define DY_COL_DARK_TEXT  DY_RGB565(0x04, 0x18, 0x1A)
#define DY_COL_PR_KEY     DY_RGB565(0x0B, 0x6E, 0x75)

uint16_t dy_gfx_blend(uint16_t fg, uint16_t bg, uint8_t alpha4);
uint16_t dy_gfx_lerp_color(uint16_t c0, uint16_t c1, uint8_t t_255);

void dy_gfx_fill_rect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color);
void dy_gfx_draw_rect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color);
void dy_gfx_fill_round_rect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r,
                            uint16_t fill, uint16_t border, uint16_t outer_bg);
void dy_gfx_fill_circle(int16_t cx, int16_t cy, int16_t r, uint16_t fg, uint16_t bg);

uint16_t dy_gfx_measure_text(const char *utf8, const dy_font_t *font);
void     dy_gfx_draw_text(int16_t x, int16_t y, const char *utf8,
                          const dy_font_t *font, uint16_t fg, uint16_t bg);
void     dy_gfx_draw_text_right(int16_t right_x, int16_t y, const char *utf8,
                                const dy_font_t *font, uint16_t fg, uint16_t bg);
void     dy_gfx_draw_text_center(int16_t cx, int16_t y, const char *utf8,
                                 const dy_font_t *font, uint16_t fg, uint16_t bg);

/* 150x150 Sinumerik ring furnace gauge (zero-framebuffer, integer math) */
void dy_gfx_draw_ring_gauge(int16_t x, int16_t y, int16_t pv_c, int16_t sp_c,
                            uint8_t tc_fault, uint8_t show_sp, uint16_t bg);

/* Live dual-trace chart (solid cyan PV + area fill, dashed amber SP, grid) */
void dy_gfx_draw_run_chart(int16_t x, int16_t y, int16_t w, int16_t h,
                           const int16_t *pv, const int16_t *sp, uint16_t count);

/* Generic polyline preview chart (auto-scaled X, fixed Y range 0..max_y) */
void dy_gfx_draw_preview_curve(int16_t x, int16_t y, int16_t w, int16_t h,
                               const int16_t *xs, const int16_t *ys, uint8_t count,
                               int16_t max_x, int16_t max_y, uint16_t line_col,
                               uint8_t fill_under, uint16_t bg);

/* Crisp vector/bitmap icons */
void dy_gfx_draw_logo_flame(int16_t x, int16_t y);
void dy_gfx_draw_tile_icon(int16_t x, int16_t y, uint8_t idx, uint16_t bg);

#ifdef __cplusplus
}
#endif

#endif /* APP_GFX_H */
