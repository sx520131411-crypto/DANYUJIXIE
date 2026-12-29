#ifndef FONT_DATA_H
#define FONT_DATA_H

#include <stdint.h>
#include "bsp_pins.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * 模块名称：点阵字库数据结构声明（Assets/font_data.h）
 * 模块职责：
 *   - 定义 16px 正文字库、12px 辅助字库（G030 精简模式可裁掉）及 36px 大数字字库接口
 *   - 配套工具：修改界面中文后执行 python tools/gen_font.py 重新生成 Assets/font_data.c
 * ============================================================================ */

typedef struct {
    uint32_t codepoint;
    uint16_t offset;
    uint8_t  w;
    uint8_t  h;
    int8_t   x_off;
    int8_t   y_off;
    uint8_t  advance;
    uint8_t  reserved;
} dy_glyph_t;

typedef struct {
    uint8_t           line_height;
    uint8_t           baseline;
    uint16_t          glyph_count;
    const dy_glyph_t *glyphs;
    const uint8_t    *bitmaps;
} dy_font_t;

extern const dy_font_t dy_font_16;
#if !DY_FONT_COMPACT
extern const dy_font_t dy_font_12;
#else
#define dy_font_12 dy_font_16
#endif
extern const dy_font_t dy_font_num36;

const dy_glyph_t *dy_font_find_glyph(const dy_font_t *font, uint32_t cp);

#ifdef __cplusplus
}
#endif

#endif /* FONT_DATA_H */
