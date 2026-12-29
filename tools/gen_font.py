#!/usr/bin/env python3
"""
Generate 4-bit anti-aliased bitmap fonts (core/dy_font.c) for Danyu Furnace HMI.
Uses Windows GDI GetGlyphOutlineW (GGO_GRAY8_BITMAP) with automatic symbol fallback,
zero external Python packages required.
"""

import ctypes
from ctypes import wintypes
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCAN_FILES = [
    os.path.join(ROOT, "App", "app_material.c"),
    os.path.join(ROOT, "App", "app_learn.c"),
    os.path.join(ROOT, "App", "app_ctrl.c"),
    os.path.join(ROOT, "App", "app_gfx.c"),
    os.path.join(ROOT, "App", "app_ui.c"),
]
OUT_C = os.path.join(ROOT, "Assets", "font_data.c")

EXTRA_CHARS = (
    "℃°·×◀▶›✔⚠↻●■（）【】、：，。；±—–　"
    "0123456789.:-+*/%()[]~# "
)

NUM36_CHARS = "0123456789:-."

# Win32 GDI definitions
GGO_METRICS = 0
GGO_GRAY8_BITMAP = 6
GDI_ERROR = 0xFFFFFFFF
GGI_MARK_NONEXISTING_GLYPHS = 1
CLEARTYPE_QUALITY = 5
ANTIALIASED_QUALITY = 4
FW_NORMAL = 400
FW_LIGHT = 300
DEFAULT_CHARSET = 1
OUT_TT_PRECIS = 4
CLIP_DEFAULT_PRECIS = 0
DEFAULT_PITCH = 0
FF_DONTCARE = 0


class POINT(ctypes.Structure):
    _fields_ = [("x", wintypes.LONG), ("y", wintypes.LONG)]


class GLYPHMETRICS(ctypes.Structure):
    _fields_ = [
        ("gmBlackBoxX", wintypes.UINT),
        ("gmBlackBoxY", wintypes.UINT),
        ("gmptGlyphOrigin", POINT),
        ("gmCellIncX", ctypes.c_short),
        ("gmCellIncY", ctypes.c_short),
    ]


class FIXED(ctypes.Structure):
    _fields_ = [("fract", wintypes.WORD), ("value", ctypes.c_short)]


class MAT2(ctypes.Structure):
    _fields_ = [
        ("eM11", FIXED),
        ("eM12", FIXED),
        ("eM21", FIXED),
        ("eM22", FIXED),
    ]


class TEXTMETRICW(ctypes.Structure):
    _fields_ = [
        ("tmHeight", wintypes.LONG),
        ("tmAscent", wintypes.LONG),
        ("tmDescent", wintypes.LONG),
        ("tmInternalLeading", wintypes.LONG),
        ("tmExternalLeading", wintypes.LONG),
        ("tmAveCharWidth", wintypes.LONG),
        ("tmMaxCharWidth", wintypes.LONG),
        ("tmWeight", wintypes.LONG),
        ("tmOverhang", wintypes.LONG),
        ("tmDigitizedAspectX", wintypes.LONG),
        ("tmDigitizedAspectY", wintypes.LONG),
        ("tmFirstChar", wintypes.WCHAR),
        ("tmLastChar", wintypes.WCHAR),
        ("tmDefaultChar", wintypes.WCHAR),
        ("tmBreakChar", wintypes.WCHAR),
        ("tmItalic", wintypes.BYTE),
        ("tmUnderlined", wintypes.BYTE),
        ("tmStruckOut", wintypes.BYTE),
        ("tmPitchAndFamily", wintypes.BYTE),
        ("tmCharSet", wintypes.BYTE),
    ]


gdi32 = ctypes.WinDLL("gdi32", use_last_error=True)
user32 = ctypes.WinDLL("user32", use_last_error=True)

gdi32.CreateCompatibleDC.argtypes = [wintypes.HDC]
gdi32.CreateCompatibleDC.restype = wintypes.HDC
gdi32.DeleteDC.argtypes = [wintypes.HDC]
gdi32.DeleteDC.restype = wintypes.BOOL
gdi32.CreateFontW.argtypes = [
    ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
    wintypes.DWORD, wintypes.DWORD, wintypes.DWORD, wintypes.DWORD,
    wintypes.DWORD, wintypes.DWORD, wintypes.DWORD, wintypes.DWORD,
    wintypes.LPCWSTR,
]
gdi32.CreateFontW.restype = wintypes.HFONT
gdi32.SelectObject.argtypes = [wintypes.HDC, wintypes.HGDIOBJ]
gdi32.SelectObject.restype = wintypes.HGDIOBJ
gdi32.DeleteObject.argtypes = [wintypes.HGDIOBJ]
gdi32.DeleteObject.restype = wintypes.BOOL
gdi32.GetTextMetricsW.argtypes = [wintypes.HDC, ctypes.POINTER(TEXTMETRICW)]
gdi32.GetTextMetricsW.restype = wintypes.BOOL
gdi32.GetGlyphIndicesW.argtypes = [
    wintypes.HDC, wintypes.LPCWSTR, ctypes.c_int,
    ctypes.POINTER(wintypes.WORD), wintypes.DWORD,
]
gdi32.GetGlyphIndicesW.restype = wintypes.DWORD
gdi32.GetGlyphOutlineW.argtypes = [
    wintypes.HDC, wintypes.UINT, wintypes.UINT,
    ctypes.POINTER(GLYPHMETRICS), wintypes.DWORD,
    ctypes.c_void_p, ctypes.POINTER(MAT2),
]
gdi32.GetGlyphOutlineW.restype = wintypes.DWORD


def collect_chars(exclude_mat_details=False):
    chars = set(" ?!-./:+-0123456789%()~#")
    chars.update(EXTRA_CHARS)
    # 先跳过 #include 行，再用词法级正则剥离 // 和 /*...*/ 注释，只采集真实 C 字符串字面量
    token_re = re.compile(r'//[^\n]*|/\*[\s\S]*?\*/|"((?:[^"\\]|\\.)*)"')
    fmt_re = re.compile(r'%(?:[+#\- 0]*(?:\d+|\*)?(?:\.\d+)?)?(?:l?[ud]|s|c)')
    for path in SCAN_FILES:
        if not os.path.exists(path):
            continue
        with open(path, "r", encoding="utf-8") as f:
            lines = [ln for ln in f if not ln.lstrip().startswith("#include")]
        if exclude_mat_details and os.path.basename(path) == "app_material.c":
            in_mats = False
            filtered_lines = []
            for ln in lines:
                if "const dy_material_t DY_MATS" in ln:
                    in_mats = True
                    filtered_lines.append(ln)
                    continue
                if in_mats:
                    if ln.strip().startswith("};"):
                        in_mats = False
                        filtered_lines.append(ln)
                        continue
                    # DY_MATS 每条仅有第 1 个字符串为牌号名(可能用16px显示)，后 2 个为介质/用途(仅12px显示)
                    strs = [m.group(1) for m in token_re.finditer(ln) if m.group(1) is not None]
                    if strs:
                        filtered_lines.append(f'"{strs[0]}"\n')
                    continue
                filtered_lines.append(ln)
            src = "".join(filtered_lines)
        else:
            src = "".join(lines)
        for m in token_re.finditer(src):
            s = m.group(1)
            if s is None:
                continue
            s = s.replace(r"\"", '"').replace(r"\\", "\\")
            s = fmt_re.sub("", s)
            for ch in s:
                if ord(ch) >= 0x20:
                    chars.add(ch)
    return sorted(chars, key=ord)


def make_mat2():
    m = MAT2()
    m.eM11.value = 1
    m.eM22.value = 1
    return m


class FontHandle:
    def __init__(self, hdc, face, px_height, weight=FW_NORMAL):
        self.hdc = hdc
        self.hfont = gdi32.CreateFontW(
            px_height, 0, 0, 0, weight, 0, 0, 0,
            DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face
        )
        self.tm = TEXTMETRICW()
        old = gdi32.SelectObject(self.hdc, self.hfont)
        gdi32.GetTextMetricsW(self.hdc, ctypes.byref(self.tm))
        gdi32.SelectObject(self.hdc, old)

    def has_glyph(self, ch):
        old = gdi32.SelectObject(self.hdc, self.hfont)
        buf = (wintypes.WORD * 1)()
        res = gdi32.GetGlyphIndicesW(self.hdc, ch, 1, buf, GGI_MARK_NONEXISTING_GLYPHS)
        gdi32.SelectObject(self.hdc, old)
        return res != GDI_ERROR and buf[0] != 0xFFFF

    def render(self, ch):
        old = gdi32.SelectObject(self.hdc, self.hfont)
        gm = GLYPHMETRICS()
        mat = make_mat2()
        sz = gdi32.GetGlyphOutlineW(
            self.hdc, ord(ch), GGO_GRAY8_BITMAP,
            ctypes.byref(gm), 0, None, ctypes.byref(mat)
        )
        if sz == GDI_ERROR:
            gdi32.SelectObject(self.hdc, old)
            return None

        if sz == 0 or gm.gmBlackBoxX == 0 or gm.gmBlackBoxY == 0:
            gdi32.SelectObject(self.hdc, old)
            return {
                "w": 0, "h": 0, "x_off": 0, "y_off": 0,
                "advance": max(1, int(gm.gmCellIncX)),
                "alpha": b"",
            }

        buf = (ctypes.c_ubyte * sz)()
        res = gdi32.GetGlyphOutlineW(
            self.hdc, ord(ch), GGO_GRAY8_BITMAP,
            ctypes.byref(gm), sz, buf, ctypes.byref(mat)
        )
        gdi32.SelectObject(self.hdc, old)
        if res == GDI_ERROR:
            return None

        w = int(gm.gmBlackBoxX)
        h = int(gm.gmBlackBoxY)
        stride = (w + 3) & ~3
        x_off = int(gm.gmptGlyphOrigin.x)
        y_off = int(self.tm.tmAscent - gm.gmptGlyphOrigin.y)
        adv = max(w + max(0, x_off), int(gm.gmCellIncX))

        # Pack 4-bit alpha (2 pixels per byte, high nibble first)
        pixels = []
        for row in range(h):
            base = row * stride
            for col in range(w):
                v64 = buf[base + col]
                a4 = min(15, (v64 * 15 + 32) // 64)
                pixels.append(a4)

        packed = bytearray()
        for i in range(0, len(pixels), 2):
            hi = pixels[i]
            lo = pixels[i + 1] if i + 1 < len(pixels) else 0
            packed.append((hi << 4) | lo)

        return {
            "w": w, "h": h, "x_off": x_off, "y_off": y_off,
            "advance": adv, "alpha": bytes(packed),
        }

    def close(self):
        if self.hfont:
            gdi32.DeleteObject(self.hfont)
            self.hfont = None


def rasterize_font(hdc, name, chars, faces_with_px):
    fonts = [FontHandle(hdc, face, px, wt) for (face, px, wt) in faces_with_px]
    primary_tm = fonts[0].tm
    line_height = int(primary_tm.tmHeight)
    baseline = int(primary_tm.tmAscent)

    glyphs = []
    bitmaps = bytearray()
    missing = []

    for ch in chars:
        rendered = None
        for fh in fonts:
            if fh.has_glyph(ch):
                rendered = fh.render(ch)
                if rendered is not None:
                    # Re-normalize y_off relative to primary baseline if fallback font used
                    if fh is not fonts[0] and rendered["h"] > 0:
                        # rendered['y_off'] was fh.tm.tmAscent - origin_y; shift to primary baseline
                        origin_y = fh.tm.tmAscent - rendered["y_off"]
                        rendered["y_off"] = baseline - origin_y
                    break
        if rendered is None:
            missing.append(ch)
            rendered = {"w": 0, "h": 0, "x_off": 0, "y_off": 0, "advance": line_height // 2, "alpha": b""}

        offset = len(bitmaps)
        bitmaps.extend(rendered["alpha"])
        glyphs.append((ord(ch), offset, rendered["w"], rendered["h"],
                       rendered["x_off"], rendered["y_off"], rendered["advance"]))

    for fh in fonts:
        fh.close()

    return {
        "name": name,
        "line_height": line_height,
        "baseline": baseline,
        "glyphs": glyphs,
        "bitmaps": bytes(bitmaps),
        "missing": missing,
    }


def format_font_c(font, guard=None):
    lines = []
    nm = font["name"]
    if guard:
        lines.append(f"#if {guard}")
    lines.append(f"static const uint8_t {nm}_bitmaps[{len(font['bitmaps'])}] = {{")
    bm = font["bitmaps"]
    for i in range(0, len(bm), 16):
        chunk = ", ".join(f"0x{b:02X}" for b in bm[i:i + 16])
        lines.append(f"    {chunk},")
    lines.append("};")
    lines.append("")
    lines.append(f"static const dy_glyph_t {nm}_glyphs[{len(font['glyphs'])}] = {{")
    for cp, off, w, h, xo, yo, adv in font["glyphs"]:
        lines.append(f"    {{ 0x{cp:04X}UL, {off:5d}U, {w:2d}U, {h:2d}U, {xo:3d}, {yo:3d}, {adv:2d}U, 0U }},")
    lines.append("};")
    lines.append("")
    lines.append(f"const dy_font_t {nm} = {{")
    lines.append(f"    {font['line_height']}U, {font['baseline']}U, {len(font['glyphs'])}U,")
    lines.append(f"    {nm}_glyphs, {nm}_bitmaps")
    lines.append("};")
    if guard:
        lines.append(f"#endif /* {guard} */")
    lines.append("")
    return "\n".join(lines)


def main():
    chars_all = collect_chars(exclude_mat_details=False)
    chars_f16 = collect_chars(exclude_mat_details=True)
    num36_chars = sorted(set(NUM36_CHARS), key=ord)

    hdc = gdi32.CreateCompatibleDC(None)
    try:
        f16_slim = rasterize_font(hdc, "dy_font_16", chars_f16, [
            ("Microsoft YaHei", 20, FW_NORMAL),
            ("Segoe UI Symbol", 18, FW_NORMAL),
            ("SimSun", 19, FW_NORMAL),
        ])
        f16_full = rasterize_font(hdc, "dy_font_16", chars_all, [
            ("Microsoft YaHei", 20, FW_NORMAL),
            ("Segoe UI Symbol", 18, FW_NORMAL),
            ("SimSun", 19, FW_NORMAL),
        ])
        f12 = rasterize_font(hdc, "dy_font_12", chars_all, [
            ("Microsoft YaHei", 16, FW_NORMAL),
            ("Segoe UI Symbol", 15, FW_NORMAL),
            ("SimSun", 15, FW_NORMAL),
        ])
        f36 = rasterize_font(hdc, "dy_font_num36", num36_chars, [
            ("Segoe UI Light", -36, FW_LIGHT),
            ("Microsoft YaHei Light", -36, FW_LIGHT),
            ("Microsoft YaHei", -36, FW_NORMAL),
        ])
    finally:
        gdi32.DeleteDC(hdc)

    parts = [
        "/* ============================================================================",
        " * 模块名称：抗锯齿点阵字库数据（Assets/font_data.c）",
        " * 生成方式：由 tools/gen_font.py 自动扫描 App/ 界面汉字与符号生成，请勿手改",
        " * ============================================================================ */",
        '#include "font_data.h"',
        "#include <stddef.h>",
        "",
        "/* Auto-generated by tools/gen_font.py - DO NOT EDIT MANUALLY */",
        "",
        "#if DY_FONT_COMPACT",
        format_font_c(f16_full),
        "#else",
        format_font_c(f16_slim),
        "#endif /* DY_FONT_COMPACT */",
        "",
        format_font_c(f12, guard="!DY_FONT_COMPACT"),
        format_font_c(f36),
        """const dy_glyph_t *dy_font_find_glyph(const dy_font_t *font, uint32_t cp)
{
    uint16_t lo = 0U;
    uint16_t hi;

    if (!font || font->glyph_count == 0U) {
        return NULL;
    }
    hi = (uint16_t)(font->glyph_count - 1U);
    while (lo <= hi) {
        uint16_t mid = (uint16_t)(lo + ((hi - lo) >> 1));
        uint32_t mcp = font->glyphs[mid].codepoint;
        if (mcp == cp) {
            return &font->glyphs[mid];
        }
        if (mcp < cp) {
            lo = (uint16_t)(mid + 1U);
        } else {
            if (mid == 0U) {
                break;
            }
            hi = (uint16_t)(mid - 1U);
        }
    }
    return NULL;
}
""",
    ]

    with open(OUT_C, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(parts))

    def sz(font):
        return len(font["bitmaps"]) + len(font["glyphs"]) * 12

    print(f"Generated {OUT_C}")
    print(f"  dy_font_16(slim) : {len(f16_slim['glyphs'])} glyphs, {sz(f16_slim)} bytes (missing={len(f16_slim['missing'])})")
    print(f"  dy_font_16(full) : {len(f16_full['glyphs'])} glyphs, {sz(f16_full)} bytes (missing={len(f16_full['missing'])})")
    print(f"  dy_font_12       : {len(f12['glyphs'])} glyphs, {sz(f12)} bytes (missing={len(f12['missing'])})")
    print(f"  dy_font_num36    : {len(f36['glyphs'])} glyphs, {sz(f36)} bytes (missing={len(f36['missing'])})")
    print(f"  Total Flash      : {sz(f16_slim) + sz(f12) + sz(f36)} bytes (Compact: {sz(f16_full) + sz(f36)} bytes)")
    for fn in (f16_slim, f16_full, f12, f36):
        if fn["missing"]:
            print(f"  MISSING in {fn['name']}: {''.join(fn['missing'])}")


if __name__ == "__main__":
    main()
