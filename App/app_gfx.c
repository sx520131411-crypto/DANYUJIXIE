/* ============================================================================
 * 模块名称：1.9 KB 行缓冲无帧缓冲绘图层实现（App/app_gfx.c）
 * 模块职责：
 *   - 纯整数实现矩形填充、圆角边缘抗锯齿、UTF-8 解码与 4-bit 灰阶汉字混合
 *   - 实现环形温度仪表的整数反正切/正弦查表逐像素着色与运行折线图裁剪绘制
 * 内存注意：
 *   - 全局行缓冲 g_line_buf 仅占 1,920 字节，每次仅刷矩形局部脏区以降低 SPI 带宽
 * ============================================================================ */
#include "app_gfx.h"
#include "app_ctrl.h"
#include "bsp_port.h"
#include <stdio.h>
#include <string.h>

static void gfx_push(const uint16_t *pixels, uint32_t count)
{
    dy_port_lcd_push_pixels(pixels, count);
    dy_ctrl_render_service();
}

/* 1920-byte scanline buffer (zero framebuffer, < 2.5 KB RAM requirement) */
static uint16_t g_line_buf[DY_LCD_W * 2U];

/* Shared chart Y lookup arrays moved off stack to keep STM32G0 call stack lean */
static int16_t s_chart_pv_y[300];
static int16_t s_chart_sp_y[300];

/* 0..45 deg atan LUT: index k = (y * 32) / x -> angle in 0.25 deg units (0..180) */
static const uint8_t ATAN_LUT[33] = {
      0U,   7U,  14U,  21U,  28U,  35U,  42U,  49U,
     56U,  63U,  69U,  76U,  82U,  88U,  94U, 100U,
    106U, 112U, 117U, 123U, 128U, 133U, 138U, 143U,
    148U, 152U, 157U, 161U, 165U, 169U, 173U, 177U, 180U
};

/* 0..90 deg sin LUT (0..90 in 5 deg steps, scaled by 1024) */
static const int16_t SIN90_LUT[19] = {
       0,   89,  178,  265,  350,  433,  512,  587,  658,  724,
     785,  840,  887,  928,  962,  989, 1008, 1020, 1024
};

static uint32_t isqrt32(uint32_t n)
{
    uint32_t x = n;
    uint32_t y;
    if (n == 0UL) {
        return 0UL;
    }
    /* Initial guess */
    y = 1UL;
    while (y < x) {
        x = (x + y) >> 1;
        y = n / x;
    }
    return x;
}

/* Angle in 0.25 deg units [0..1440) from +X clockwise (screen Y down) */
static uint16_t iatan2_q4deg(int16_t dy, int16_t dx)
{
    int16_t ax = (dx < 0) ? (int16_t)(-dx) : dx;
    int16_t ay = (dy < 0) ? (int16_t)(-dy) : dy;
    uint16_t a;

    if (ax == 0 && ay == 0) {
        return 0U;
    }
    if (ax >= ay) {
        uint16_t idx = (uint16_t)(((uint32_t)ay * 32UL) / (uint32_t)ax);
        a = ATAN_LUT[idx];
    } else {
        uint16_t idx = (uint16_t)(((uint32_t)ax * 32UL) / (uint32_t)ay);
        a = (uint16_t)(360U - ATAN_LUT[idx]);
    }

    if (dx >= 0 && dy >= 0) {
        return a;
    }
    if (dx < 0 && dy >= 0) {
        return (uint16_t)(720U - a);
    }
    if (dx < 0 && dy < 0) {
        return (uint16_t)(720U + a);
    }
    return (uint16_t)(1440U - a);
}

static void isin_cos_deg(int16_t deg, int32_t *sin_1024, int32_t *cos_1024)
{
    int16_t d = (int16_t)(deg % 360);
    int16_t q;
    int16_t rem;
    int16_t idx;
    int32_t s;
    int32_t c;

    if (d < 0) {
        d = (int16_t)(d + 360);
    }
    q = (int16_t)(d / 90);
    rem = (int16_t)(d % 90);
    idx = (int16_t)(rem / 5);
    {
        int16_t frac = (int16_t)(rem % 5);
        s = SIN90_LUT[idx] + ((SIN90_LUT[idx + 1] - SIN90_LUT[idx]) * frac) / 5;
        idx = (int16_t)((90 - rem) / 5);
        frac = (int16_t)((90 - rem) % 5);
        c = SIN90_LUT[idx] + ((SIN90_LUT[idx + 1] - SIN90_LUT[idx]) * frac) / 5;
    }
    switch (q) {
    case 0: *sin_1024 = s;  *cos_1024 = c;  break;
    case 1: *sin_1024 = c;  *cos_1024 = -s; break;
    case 2: *sin_1024 = -s; *cos_1024 = -c; break;
    default:*sin_1024 = -c; *cos_1024 = s;  break;
    }
}

uint16_t dy_gfx_blend(uint16_t fg, uint16_t bg, uint8_t alpha4)
{
    uint32_t a16;
    uint32_t fg32;
    uint32_t bg32;
    uint32_t res;

    if (alpha4 == 0U) {
        return bg;
    }
    if (alpha4 >= 15U) {
        return fg;
    }
    a16  = (uint32_t)(alpha4 + (alpha4 >> 3)); /* 1..15 -> 1..16 */
    fg32 = ((uint32_t)(fg & 0x07E0U) << 16) | (uint32_t)(fg & 0xF81FU);
    bg32 = ((uint32_t)(bg & 0x07E0U) << 16) | (uint32_t)(bg & 0xF81FU);
    res  = ((bg32 * (16UL - a16) + fg32 * a16) >> 4) & 0x07E0F81FUL;
    return (uint16_t)((res >> 16) | (res & 0xFFFFUL));
}

uint16_t dy_gfx_lerp_color(uint16_t c0, uint16_t c1, uint8_t t_255)
{
    uint32_t r0 = (uint32_t)(c0 >> 11) & 0x1FUL;
    uint32_t g0 = (uint32_t)(c0 >> 5)  & 0x3FUL;
    uint32_t b0 = (uint32_t)c0         & 0x1FUL;
    uint32_t r1 = (uint32_t)(c1 >> 11) & 0x1FUL;
    uint32_t g1 = (uint32_t)(c1 >> 5)  & 0x3FUL;
    uint32_t b1 = (uint32_t)c1         & 0x1FUL;
    uint32_t inv = 255UL - t_255;
    uint32_t r = (r0 * inv + r1 * t_255 + 127UL) / 255UL;
    uint32_t g = (g0 * inv + g1 * t_255 + 127UL) / 255UL;
    uint32_t b = (b0 * inv + b1 * t_255 + 127UL) / 255UL;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static uint8_t clip_rect(int16_t *x, int16_t *y, int16_t *w, int16_t *h)
{
    if (*w <= 0 || *h <= 0) {
        return 0U;
    }
    if (*x < 0) { *w = (int16_t)(*w + *x); *x = 0; }
    if (*y < 0) { *h = (int16_t)(*h + *y); *y = 0; }
    if (*x + *w > (int16_t)DY_LCD_W) { *w = (int16_t)((int16_t)DY_LCD_W - *x); }
    if (*y + *h > (int16_t)DY_LCD_H) { *h = (int16_t)((int16_t)DY_LCD_H - *y); }
    return (*w > 0 && *h > 0) ? 1U : 0U;
}

void dy_gfx_fill_rect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color)
{
    uint32_t total;
    uint32_t chunk;
    uint16_t i;

    if (!clip_rect(&x, &y, &w, &h)) {
        return;
    }
    total = (uint32_t)w * (uint32_t)h;
    chunk = (total < (DY_LCD_W * 2U)) ? total : (DY_LCD_W * 2U);
    for (i = 0U; i < chunk; i++) {
        g_line_buf[i] = color;
    }
    dy_port_lcd_set_window((uint16_t)x, (uint16_t)y,
                           (uint16_t)(x + w - 1), (uint16_t)(y + h - 1));
    while (total > 0UL) {
        uint32_t n = (total < chunk) ? total : chunk;
        gfx_push(g_line_buf, n);
        total -= n;
    }
}

void dy_gfx_draw_rect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color)
{
    if (w <= 0 || h <= 0) {
        return;
    }
    dy_gfx_fill_rect(x, y, w, 1, color);
    dy_gfx_fill_rect(x, (int16_t)(y + h - 1), w, 1, color);
    dy_gfx_fill_rect(x, y, 1, h, color);
    dy_gfx_fill_rect((int16_t)(x + w - 1), y, 1, h, color);
}

void dy_gfx_fill_round_rect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r,
                            uint16_t fill, uint16_t border, uint16_t outer_bg)
{
    int16_t cx0;
    int16_t cy0;
    int16_t cx1;
    int16_t cy1;
    int16_t cw;
    int16_t row;
    int16_t col;
    uint8_t has_bd = (border != fill) ? 1U : 0U;

    if (w <= 0 || h <= 0) {
        return;
    }
    cx0 = (x < 0) ? 0 : x;
    cy0 = (y < 0) ? 0 : y;
    cx1 = (x + w > (int16_t)DY_LCD_W) ? (int16_t)DY_LCD_W : (int16_t)(x + w);
    cy1 = (y + h > (int16_t)DY_LCD_H) ? (int16_t)DY_LCD_H : (int16_t)(y + h);
    cw  = (int16_t)(cx1 - cx0);
    if (cw <= 0 || cy1 <= cy0) {
        return;
    }
    if (r < 0) { r = 0; }
    if (r * 2 > w) { r = (int16_t)(w / 2); }
    if (r * 2 > h) { r = (int16_t)(h / 2); }

    dy_port_lcd_set_window((uint16_t)cx0, (uint16_t)cy0,
                           (uint16_t)(cx1 - 1), (uint16_t)(cy1 - 1));

    for (row = (int16_t)(cy0 - y); row < (int16_t)(cy1 - y); row++) {
        int16_t ry = -1;
        if (row < r) {
            ry = (int16_t)(r - 1 - row);
        } else if (row >= h - r) {
            ry = (int16_t)(row - (h - r));
        }
        for (col = (int16_t)(cx0 - x); col < (int16_t)(cx1 - x); col++) {
            uint16_t c = fill;
            if (ry >= 0 && (col < r || col >= w - r)) {
                int16_t rx = (col < r) ? (int16_t)(r - 1 - col) : (int16_t)(col - (w - r));
                int32_t d2 = (int32_t)rx * rx + (int32_t)ry * ry;
                int32_t r2 = (int32_t)r * r;
                if (d2 > r2) {
                    c = outer_bg;
                } else if (has_bd && d2 > (int32_t)(r - 1) * (r - 1)) {
                    c = border;
                }
            } else if (has_bd && (row == 0 || row == h - 1 || col == 0 || col == w - 1)) {
                c = border;
            }
            g_line_buf[col - (cx0 - x)] = c;
        }
        gfx_push(g_line_buf, (uint32_t)cw);
    }
}

void dy_gfx_fill_circle(int16_t cx, int16_t cy, int16_t r, uint16_t fg, uint16_t bg)
{
    int16_t cx0, cy0, cx1, cy1, cw;
    int16_t row;
    int16_t col;
    int32_t r_out2;
    int32_t r_in2;

    if (r <= 0 || r > (int16_t)DY_LCD_W) {
        return;
    }
    cx0 = ((int16_t)(cx - r) < 0) ? 0 : (int16_t)(cx - r);
    cy0 = ((int16_t)(cy - r) < 0) ? 0 : (int16_t)(cy - r);
    cx1 = ((int16_t)(cx + r + 1) > (int16_t)DY_LCD_W) ? (int16_t)DY_LCD_W : (int16_t)(cx + r + 1);
    cy1 = ((int16_t)(cy + r + 1) > (int16_t)DY_LCD_H) ? (int16_t)DY_LCD_H : (int16_t)(cy + r + 1);
    cw  = (int16_t)(cx1 - cx0);
    if (cw <= 0 || cy1 <= cy0) {
        return;
    }

    r_out2 = (int32_t)(r * 2 + 1) * (r * 2 + 1);
    r_in2  = (r > 1) ? (int32_t)(r * 2 - 1) * (r * 2 - 1) : 0;

    dy_port_lcd_set_window((uint16_t)cx0, (uint16_t)cy0,
                           (uint16_t)(cx1 - 1), (uint16_t)(cy1 - 1));
    for (row = (int16_t)(cy0 - cy); row < (int16_t)(cy1 - cy); row++) {
        for (col = (int16_t)(cx0 - cx); col < (int16_t)(cx1 - cx); col++) {
            int32_t d2 = ((int32_t)col * 2) * ((int32_t)col * 2) +
                         ((int32_t)row * 2) * ((int32_t)row * 2);
            uint16_t c;
            if (d2 <= r_in2) {
                c = fg;
            } else if (d2 <= r_out2) {
                c = dy_gfx_blend(fg, bg, 8U);
            } else {
                c = bg;
            }
            g_line_buf[col - (cx0 - cx)] = c;
        }
        gfx_push(g_line_buf, (uint32_t)cw);
    }
}

static uint32_t utf8_next(const char **p)
{
    const uint8_t *s = (const uint8_t *)(*p);
    uint32_t cp;

    if (*s == 0U) {
        return 0UL;
    }
    if ((s[0] & 0x80U) == 0U) {
        cp = s[0];
        *p += 1;
    } else if ((s[0] & 0xE0U) == 0xC0U && (s[1] & 0xC0U) == 0x80U) {
        cp = ((uint32_t)(s[0] & 0x1FU) << 6) | (uint32_t)(s[1] & 0x3FU);
        *p += 2;
    } else if ((s[0] & 0xF0U) == 0xE0U && (s[1] & 0xC0U) == 0x80U && (s[2] & 0xC0U) == 0x80U) {
        cp = ((uint32_t)(s[0] & 0x0FU) << 12) | ((uint32_t)(s[1] & 0x3FU) << 6) |
             (uint32_t)(s[2] & 0x3FU);
        *p += 3;
    } else if ((s[0] & 0xF8U) == 0xF0U && (s[1] & 0xC0U) == 0x80U &&
               (s[2] & 0xC0U) == 0x80U && (s[3] & 0xC0U) == 0x80U) {
        cp = ((uint32_t)(s[0] & 0x07U) << 18) | ((uint32_t)(s[1] & 0x3FU) << 12) |
             ((uint32_t)(s[2] & 0x3FU) << 6) | (uint32_t)(s[3] & 0x3FU);
        *p += 4;
    } else {
        cp = '?';
        *p += 1;
    }
    return cp;
}

static const dy_glyph_t *lookup_glyph(const dy_font_t *font, uint32_t cp,
                                        const dy_font_t **actual_font)
{
    const dy_glyph_t *g = dy_font_find_glyph(font, cp);
#if !DY_FONT_COMPACT
    if (!g) {
        const dy_font_t *alt = (font == &dy_font_16) ? &dy_font_12
                               : ((font == &dy_font_12) ? &dy_font_16 : NULL);
        if (alt) {
            g = dy_font_find_glyph(alt, cp);
            if (g) {
                if (actual_font) { *actual_font = alt; }
                return g;
            }
        }
    }
#endif
    if (actual_font) { *actual_font = font; }
    return g;
}

uint16_t dy_gfx_measure_text(const char *utf8, const dy_font_t *font)
{
    uint16_t w = 0U;
    const char *p = utf8;
    uint32_t cp;

    if (!utf8 || !font) {
        return 0U;
    }
    while ((cp = utf8_next(&p)) != 0UL) {
        const dy_glyph_t *g = lookup_glyph(font, cp, NULL);
        if (g) {
            w = (uint16_t)(w + g->advance);
        } else {
            w = (uint16_t)(w + (font->line_height >> 1));
        }
    }
    return w;
}

void dy_gfx_draw_text(int16_t x, int16_t y, const char *utf8,
                      const dy_font_t *font, uint16_t fg, uint16_t bg)
{
    const char *p = utf8;
    uint32_t cp;
    int16_t cx = x;

    if (!utf8 || !font) {
        return;
    }

    while ((cp = utf8_next(&p)) != 0UL) {
        const dy_font_t *af = font;
        const dy_glyph_t *g = lookup_glyph(font, cp, &af);
        if (!g) {
            cx = (int16_t)(cx + (int16_t)(font->line_height >> 1));
            continue;
        }

        if (g->w > 0U && g->h > 0U) {
            int16_t base_shift = (af != font) ? (int16_t)((int16_t)font->baseline - (int16_t)af->baseline) : 0;
            int16_t gx = (int16_t)(cx + g->x_off);
            int16_t gy = (int16_t)(y + base_shift + g->y_off);
            int16_t gw = (int16_t)g->w;
            int16_t gh = (int16_t)g->h;
            int16_t row;
            int16_t col;

            if (gx >= 0 && gy >= 0 && gx + gw <= (int16_t)DY_LCD_W &&
                gy + gh <= (int16_t)DY_LCD_H && gw <= (int16_t)DY_LCD_W) {
                const uint8_t *bm = &af->bitmaps[g->offset];
                uint32_t idx = 0UL;
                dy_port_lcd_set_window((uint16_t)gx, (uint16_t)gy,
                                       (uint16_t)(gx + gw - 1), (uint16_t)(gy + gh - 1));
                for (row = 0; row < gh; row++) {
                    for (col = 0; col < gw; col++) {
                        uint8_t byte = bm[idx >> 1];
                        uint8_t a4 = ((idx & 1UL) == 0UL) ? (uint8_t)(byte >> 4) : (uint8_t)(byte & 0x0FU);
                        g_line_buf[col] = dy_gfx_blend(fg, bg, a4);
                        idx++;
                    }
                    gfx_push(g_line_buf, (uint32_t)gw);
                }
            }
        }
        cx = (int16_t)(cx + g->advance);
    }
}

void dy_gfx_draw_text_right(int16_t right_x, int16_t y, const char *utf8,
                            const dy_font_t *font, uint16_t fg, uint16_t bg)
{
    uint16_t w = dy_gfx_measure_text(utf8, font);
    dy_gfx_draw_text((int16_t)(right_x - (int16_t)w), y, utf8, font, fg, bg);
}

void dy_gfx_draw_text_center(int16_t cx, int16_t y, const char *utf8,
                             const dy_font_t *font, uint16_t fg, uint16_t bg)
{
    uint16_t w = dy_gfx_measure_text(utf8, font);
    dy_gfx_draw_text((int16_t)(cx - (int16_t)(w >> 1)), y, utf8, font, fg, bg);
}

static uint16_t ring_temp_color(int16_t frac_255)
{
    if (frac_255 < 128) {
        return dy_gfx_lerp_color(DY_COL_CYAN, DY_COL_AMBER, (uint8_t)(frac_255 * 2));
    }
    return dy_gfx_lerp_color(DY_COL_AMBER, DY_COL_RED, (uint8_t)((frac_255 - 128) * 2));
}

void dy_gfx_draw_ring_gauge(int16_t x, int16_t y, int16_t pv_c, int16_t sp_c,
                            uint8_t tc_fault, uint8_t show_sp, uint16_t bg)
{
    const int16_t SZ   = 150;
    const int16_t C    = 75;
    const int32_t R    = 58;
    const int32_t HW_X16 = 72; /* 4.5 px half-width -> 9 px ring stroke */
    int32_t pv_clamped = tc_fault ? 0 : (pv_c < 0 ? 0 : (pv_c > 1000 ? 1000 : pv_c));
    int32_t sp_clamped = (sp_c < 0 ? 0 : (sp_c > 1000 ? 1000 : sp_c));
    int32_t pv_q4deg   = (pv_clamped * 1080L) / 1000L; /* 270 deg * 4 = 1080 */
    int16_t pv_frac255 = (int16_t)((pv_clamped * 255L) / 1000L);
    uint16_t arc_col   = ring_temp_color(pv_frac255);

    int32_t sp_sin, sp_cos;
    int16_t sp_mx = 0, sp_my = 0;
    int16_t row, col;
    char pv_buf[12];

    if (show_sp) {
        int16_t sp_deg = (int16_t)(135 + (sp_clamped * 270L) / 1000L);
        isin_cos_deg(sp_deg, &sp_sin, &sp_cos);
        sp_mx = (int16_t)(C + (R * sp_cos + 512) / 1024);
        sp_my = (int16_t)(C + (R * sp_sin + 512) / 1024);
    }

    dy_port_lcd_set_window((uint16_t)x, (uint16_t)y,
                           (uint16_t)(x + SZ - 1), (uint16_t)(y + SZ - 1));

    for (row = 0; row < SZ; row++) {
        int16_t dy = (int16_t)(row - C);
        for (col = 0; col < SZ; col++) {
            int16_t dx = (int16_t)(col - C);
            int32_t d2 = (int32_t)dx * dx + (int32_t)dy * dy;
            uint16_t px = bg;

            if (d2 >= 49L * 49L && d2 <= 67L * 67L) {
                uint32_t r_x16 = isqrt32((uint32_t)d2 * 256UL);
                int32_t dist_from_center = (int32_t)r_x16 - R * 16L;
                int32_t ad = (dist_from_center < 0) ? -dist_from_center : dist_from_center;

                if (ad <= HW_X16 + 16L) {
                    uint16_t ang = iatan2_q4deg(dy, dx);
                    int32_t rel = (ang >= 540U) ? (int32_t)(ang - 540U) : (int32_t)(ang + 900U);
                    uint8_t a4 = (ad <= HW_X16) ? 15U
                                                : (uint8_t)(((HW_X16 + 16L - ad) * 15L) / 16L);
                    if (rel <= 1080L) {
                        uint16_t fg = (pv_clamped > 4 && rel <= pv_q4deg) ? arc_col : DY_COL_TRACK;
                        px = dy_gfx_blend(fg, bg, a4);
                    }
                }
            }

            /* Amber setpoint dot on ring */
            if (show_sp) {
                int16_t mdx = (int16_t)(col - sp_mx);
                int16_t mdy = (int16_t)(row - sp_my);
                int32_t md2 = (int32_t)mdx * mdx + (int32_t)mdy * mdy;
                if (md2 <= 25L) {
                    px = DY_COL_AMBER;
                } else if (md2 <= 42L) {
                    px = DY_COL_BG;
                }
            }

            g_line_buf[col] = px;
        }
        gfx_push(g_line_buf, (uint32_t)SZ);
    }

    /* Inner gauge text */
    dy_gfx_draw_text_center((int16_t)(x + C), (int16_t)(y + 34), "炉温",
                            &dy_font_12, DY_COL_MUTED, bg);
    if (tc_fault) {
        snprintf(pv_buf, sizeof(pv_buf), "----");
    } else {
        snprintf(pv_buf, sizeof(pv_buf), "%d", (int)pv_c);
    }
    dy_gfx_draw_text_center((int16_t)(x + C), (int16_t)(y + 52), pv_buf,
                            &dy_font_num36, DY_COL_TEXT, bg);
    dy_gfx_draw_text_center((int16_t)(x + C), (int16_t)(y + 96), "℃",
                            &dy_font_12, DY_COL_MUTED, bg);
}

void dy_gfx_draw_run_chart(int16_t x, int16_t y, int16_t w, int16_t h,
                           const int16_t *pv, const int16_t *sp, uint16_t count)
{
    int16_t *pv_y = s_chart_pv_y;
    int16_t *sp_y = s_chart_sp_y;
    int16_t col, row;
    int16_t y_grid[4];
    int16_t gw;

    if (w <= 3 || h <= 4 || w > 300 || x < 0 || y < 0 ||
        x + w > (int16_t)DY_LCD_W || y + h > (int16_t)DY_LCD_H) {
        return;
    }

    dy_gfx_fill_round_rect(x, y, w, h, 5, DY_COL_INPUT, DY_COL_BORDER, DY_COL_BG);

    gw = (int16_t)(w - 2);
    y_grid[0] = (int16_t)(h - 1 - (250L * (h - 2)) / 1100L);
    y_grid[1] = (int16_t)(h - 1 - (500L * (h - 2)) / 1100L);
    y_grid[2] = (int16_t)(h - 1 - (750L * (h - 2)) / 1100L);
    y_grid[3] = (int16_t)(h - 1 - (1000L * (h - 2)) / 1100L);

    if (count >= 2U) {
        for (col = 0; col < gw; col++) {
            uint32_t pos_x256 = ((uint32_t)col * (uint32_t)(count - 1U) * 256UL) / (uint32_t)(gw - 1);
            uint16_t i0 = (uint16_t)(pos_x256 >> 8);
            uint16_t i1 = (i0 + 1U < count) ? (uint16_t)(i0 + 1U) : i0;
            uint32_t frac = pos_x256 & 0xFFUL;
            int32_t v_pv = ((int32_t)pv[i0] * (256L - (int32_t)frac) + (int32_t)pv[i1] * (int32_t)frac) >> 8;
            int32_t v_sp = ((int32_t)sp[i0] * (256L - (int32_t)frac) + (int32_t)sp[i1] * (int32_t)frac) >> 8;

            if (v_pv < 0) { v_pv = 0; } else if (v_pv > 1100) { v_pv = 1100; }
            if (v_sp < 0) { v_sp = 0; } else if (v_sp > 1100) { v_sp = 1100; }

            pv_y[col] = (int16_t)(h - 2 - (v_pv * (h - 4)) / 1100L);
            sp_y[col] = (int16_t)(h - 2 - (v_sp * (h - 4)) / 1100L);
        }
    }

    dy_port_lcd_set_window((uint16_t)(x + 1), (uint16_t)(y + 1),
                           (uint16_t)(x + w - 2), (uint16_t)(y + h - 2));

    for (row = 1; row < h - 1; row++) {
        uint8_t is_grid = (row == y_grid[0] || row == y_grid[1] ||
                           row == y_grid[2] || row == y_grid[3]) ? 1U : 0U;
        for (col = 0; col < gw; col++) {
            uint16_t c = is_grid ? DY_COL_GRID : DY_COL_INPUT;
            if (count >= 2U) {
                int16_t py = pv_y[col];
                int16_t py_prev = (col > 0) ? pv_y[col - 1] : py;
                int16_t p_lo = (py < py_prev) ? py : py_prev;
                int16_t p_hi = (py > py_prev) ? py : py_prev;
                int16_t sy = sp_y[col];
                int16_t sy_prev = (col > 0) ? sp_y[col - 1] : sy;
                int16_t s_lo = (sy < sy_prev) ? sy : sy_prev;
                int16_t s_hi = (sy > sy_prev) ? sy : sy_prev;

                if (row > py) {
                    /* Translucent gradient area fill under PV curve */
                    uint8_t fade = (uint8_t)(5U - ((row - py) * 5) / (h - py + 1));
                    c = dy_gfx_blend(DY_COL_CYAN, c, fade);
                }
                if (((col / 4) & 1) == 0 && row >= s_lo && row <= s_hi + 1) {
                    c = DY_COL_AMBER;
                }
                if (row >= p_lo && row <= p_hi + 1) {
                    c = DY_COL_CYAN;
                }
            }
            g_line_buf[col] = c;
        }
        gfx_push(g_line_buf, (uint32_t)gw);
    }

    dy_gfx_draw_text((int16_t)(x + 5), (int16_t)(y + 3), "1000", &dy_font_12, DY_COL_MUTED, DY_COL_INPUT);
    dy_gfx_draw_text((int16_t)(x + 5), (int16_t)(y + (h >> 1) - 6), "500", &dy_font_12, DY_COL_MUTED, DY_COL_INPUT);
}

void dy_gfx_draw_preview_curve(int16_t x, int16_t y, int16_t w, int16_t h,
                               const int16_t *xs, const int16_t *ys, uint8_t count,
                               int16_t max_x, int16_t max_y, uint16_t line_col,
                               uint8_t fill_under, uint16_t bg)
{
    int16_t *py = s_chart_pv_y;
    int16_t col, row;
    uint8_t seg = 0U;

    if (w <= 1 || h <= 1 || w > 220 || count < 2U || max_x <= 0 || max_y <= 0 ||
        x < 0 || y < 0 || x + w > (int16_t)DY_LCD_W || y + h > (int16_t)DY_LCD_H) {
        return;
    }

    for (col = 0; col < w; col++) {
        int32_t xv = ((int32_t)col * (int32_t)max_x) / (w - 1);
        int32_t yv;
        while (seg + 2U < count && xv > xs[seg + 1U]) {
            seg++;
        }
        {
            int32_t x0 = xs[seg];
            int32_t x1 = xs[seg + 1U];
            int32_t y0 = ys[seg];
            int32_t y1 = ys[seg + 1U];
            if (x1 == x0) {
                yv = y1;
            } else {
                yv = y0 + ((y1 - y0) * (xv - x0)) / (x1 - x0);
            }
        }
        if (yv < 0) { yv = 0; } else if (yv > max_y) { yv = max_y; }
        py[col] = (int16_t)(h - 1 - (yv * (h - 2)) / max_y);
    }

    dy_port_lcd_set_window((uint16_t)x, (uint16_t)y,
                           (uint16_t)(x + w - 1), (uint16_t)(y + h - 1));

    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            uint16_t c = bg;
            int16_t ycur = py[col];
            int16_t yprv = (col > 0) ? py[col - 1] : ycur;
            int16_t lo = (ycur < yprv) ? ycur : yprv;
            int16_t hi = (ycur > yprv) ? ycur : yprv;

            if (fill_under && row > ycur) {
                uint8_t a = (uint8_t)(6U - ((row - ycur) * 5) / (h - ycur + 1));
                c = dy_gfx_blend(line_col, bg, a);
            }
            if (row >= lo && row <= hi + 1) {
                c = line_col;
            }
            g_line_buf[col] = c;
        }
        gfx_push(g_line_buf, (uint32_t)w);
    }
}

void dy_gfx_draw_logo_flame(int16_t x, int16_t y)
{
    static const uint8_t FLAME[14] = {
        0x08, 0x0C, 0x1C, 0x1E, 0x3E, 0x7E, 0x7F,
        0xFF, 0xFF, 0x7E, 0x7E, 0x3C, 0x18, 0x00
    };
    int16_t r, c;
    dy_gfx_fill_round_rect(x, y, 20, 20, 4, DY_COL_CYAN, DY_COL_CYAN, DY_COL_HD_TOP);
    for (r = 0; r < 14; r++) {
        for (c = 0; c < 8; c++) {
            if ((FLAME[r] & (0x80U >> c)) != 0U) {
                dy_gfx_fill_rect((int16_t)(x + 6 + c), (int16_t)(y + 3 + r), 1, 1, DY_COL_DARK_TEXT);
            }
        }
    }
}

void dy_gfx_draw_tile_icon(int16_t x, int16_t y, uint8_t idx, uint16_t bg)
{
    /* Clean 28x28 geometric Sinumerik icons */
    if (idx == 0U) {
        /* Auto: circular arrow */
        int16_t r = 11;
        int16_t row, col;
        for (row = -13; row <= 13; row++) {
            for (col = -13; col <= 13; col++) {
                int32_t d2 = (int32_t)col * col + (int32_t)row * row;
                if (d2 >= 9 * 9 && d2 <= r * r && !(col > 2 && row < -2)) {
                    g_line_buf[col + 13] = DY_COL_CYAN;
                } else {
                    g_line_buf[col + 13] = bg;
                }
            }
            dy_port_lcd_set_window((uint16_t)(x + 1), (uint16_t)(y + 14 + row),
                                   (uint16_t)(x + 27), (uint16_t)(y + 14 + row));
            gfx_push(g_line_buf, 27UL);
        }
        /* Arrowhead */
        dy_gfx_fill_rect((int16_t)(x + 19), (int16_t)(y + 5), 5, 2, DY_COL_CYAN);
        dy_gfx_fill_rect((int16_t)(x + 22), (int16_t)(y + 3), 2, 5, DY_COL_CYAN);
    } else if (idx == 1U) {
        /* Manual: dual sliders */
        dy_gfx_fill_rect((int16_t)(x + 3), (int16_t)(y + 8), 11, 2, DY_COL_CYAN);
        dy_gfx_fill_rect((int16_t)(x + 21), (int16_t)(y + 8), 4, 2, DY_COL_CYAN);
        dy_gfx_fill_circle((int16_t)(x + 17), (int16_t)(y + 9), 3, DY_COL_CYAN, bg);

        dy_gfx_fill_rect((int16_t)(x + 3), (int16_t)(y + 19), 4, 2, DY_COL_CYAN);
        dy_gfx_fill_rect((int16_t)(x + 13), (int16_t)(y + 19), 12, 2, DY_COL_CYAN);
        dy_gfx_fill_circle((int16_t)(x + 10), (int16_t)(y + 20), 3, DY_COL_CYAN, bg);
    } else {
        /* Settings: gear ring */
        int16_t row, col;
        for (row = -13; row <= 13; row++) {
            for (col = -13; col <= 13; col++) {
                int32_t d2 = (int32_t)col * col + (int32_t)row * row;
                uint8_t on = (uint8_t)((d2 >= 16 && d2 <= 30) || (d2 >= 64 && d2 <= 105));
                if (!on && d2 > 105 && d2 <= 156) {
                    if ((col >= -2 && col <= 2) || (row >= -2 && row <= 2)) {
                        on = 1U;
                    }
                }
                g_line_buf[col + 13] = on ? DY_COL_CYAN : bg;
            }
            dy_port_lcd_set_window((uint16_t)(x + 1), (uint16_t)(y + 14 + row),
                                   (uint16_t)(x + 27), (uint16_t)(y + 14 + row));
            gfx_push(g_line_buf, 27UL);
        }
    }
}
