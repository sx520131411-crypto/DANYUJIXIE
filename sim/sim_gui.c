/* ============================================================================
 * 模块名称：PC 端可实操桌面模拟控制器（sim/sim_gui.c）
 * 模块职责：
 *   1. 直接链接真实单片机核心代码（app_material / app_learn / app_ctrl / app_gfx / app_ui）
 *      与中文字库（font_data.c），在 Windows 桌面上真实运行完整控制器程序。
 *   2. 左侧 1.5 倍放大显示 480x320 Sinumerik 彩屏，支持鼠标滚轮/按键旋转、点击确认、
 *      右键/Esc 返回、F5 启动、F6 停止与报警复位，支持按住旋钮 0.7 秒触发长按返回。
 *   3. 右侧提供虚拟硬件面板：三色塔灯、SSR 调功指示灯、主接触器状态、炉温/功率/电流、
 *      1x~300x 时间倍率加速（60x/300x 一两分钟走完一炉）、一键冷却/超温、炉门/急停/
 *      独立超温/热电偶断线/偏差/加热丝故障注入、以及文件持久化虚拟 Flash（sim_nvm.bin）。
 * 常见操作：
 *   - 编译运行：双击根目录 "启动电脑实操模拟器.bat" 或运行 tools/build_gui_sim.ps1 -Launch
 * ============================================================================ */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bsp_port.h"
#include "bsp_pins.h"
#include "app_ctrl.h"
#include "app_learn.h"
#include "app_ui.h"

/* ----------------------------------------------------------------------------
 * 窗口尺寸与控件 ID 定义
 * ---------------------------------------------------------------------------- */
#define SIM_WIN_W       1044
#define SIM_WIN_H       586
#define LCD_X           16
#define LCD_Y           16
#define LCD_VIEW_W      720 /* 480 * 1.5 */
#define LCD_VIEW_H      480 /* 320 * 1.5 */
#define PANEL_X         754
#define PANEL_W         274
#define TIMER_UI_ID     1U
#define TIMER_UI_MS     16U

enum {
    IDC_BTN_ENC_L = 101,
    IDC_BTN_ENC_R,
    IDC_BTN_ENC_OK,
    IDC_BTN_BACK,
    IDC_BTN_START,
    IDC_BTN_STOP,

    IDC_BTN_SPD_1 = 201,
    IDC_BTN_SPD_10,
    IDC_BTN_SPD_60,
    IDC_BTN_SPD_300,
    IDC_BTN_COOL_25,
    IDC_BTN_HEAT_1045,
    IDC_CHK_AUDIO,

    IDC_CHK_DOOR = 301,
    IDC_CHK_ESTOP,
    IDC_CHK_OVP,
    IDC_CHK_TC1_FAIL,
    IDC_CHK_TC2_DEV,
    IDC_CHK_HEATER_FAIL,

    IDC_BTN_REBOOT = 401,
    IDC_BTN_WIPE_NVM
};

/* ----------------------------------------------------------------------------
 * 虚拟硬件状态
 * ---------------------------------------------------------------------------- */
static uint16_t s_fb[DY_LCD_W * DY_LCD_H];
static uint32_t s_argb[DY_LCD_W * DY_LCD_H];
static uint16_t s_win_x0 = 0U, s_win_y0 = 0U, s_win_x1 = 0U, s_win_y1 = 0U;
static uint16_t s_cur_x = 0U, s_cur_y = 0U;
static uint8_t  s_lcd_bright = 80U;

static uint32_t s_sim_ms = 0UL;
static DWORD    s_last_tick = 0UL;
static double   s_temp_c = 25.0;
static double   s_plant_1x_acc = 0.0;
static double   s_fast_sec_acc = 0.0;
static uint16_t s_speed = 1U;

static int16_t  s_enc_delta = 0;
static uint16_t s_btn_enc_ms = 0U;
static uint16_t s_btn_start_ms = 0U;
static uint16_t s_btn_stop_ms = 0U;
static uint8_t  s_key_enc_held = 0U;

static uint8_t  s_door_open = 0U;
static uint8_t  s_estop = 0U;
static uint8_t  s_ovp = 0U;
static uint8_t  s_tc1_fault = 0U;
static uint8_t  s_tc2_dev = 0U;
static uint8_t  s_heater_fail = 0U;

static uint8_t  s_ssr_out = 0U;
static uint8_t  s_cont_out = 0U;
static uint8_t  s_lamp_g = 0U;
static uint8_t  s_lamp_y = 0U;
static uint8_t  s_lamp_r = 0U;

static volatile uint16_t s_buzz_freq = 0U;
static volatile uint8_t  s_buzz_vol = 0U;
static volatile LONG     s_audio_en = 1L;
static volatile LONG     s_audio_quit = 0L;
static HANDLE            s_audio_thread = NULL;

/* 3 槽位文件持久化虚拟 Flash */
#define NVM_FILE_MAGIC 0x4E564D33UL
typedef struct {
    uint32_t magic;
    uint8_t  valid[3];
    uint8_t  rsv;
    uint8_t  pages[3][2048];
} sim_nvm_file_t;

static sim_nvm_file_t s_nvm;
static WCHAR          s_nvm_path[MAX_PATH];

static HWND   s_hwnd = NULL;
static HFONT  s_font_ui = NULL;
static HFONT  s_font_bold = NULL;
static HFONT  s_font_mono = NULL;
static HBRUSH s_br_bg = NULL;
static HBRUSH s_br_card = NULL;

/* ----------------------------------------------------------------------------
 * 虚拟 Flash 读写（自动保存到 sim_nvm.bin，断电重启不丢失）
 * ---------------------------------------------------------------------------- */
static void init_nvm_path(void)
{
    WCHAR exe_path[MAX_PATH];
    DWORD len = GetModuleFileNameW(NULL, exe_path, MAX_PATH);
    if (len > 0UL && len < MAX_PATH) {
        WCHAR *slash = wcsrchr(exe_path, L'\\');
        if (slash) {
            *(slash + 1) = L'\0';
            _snwprintf(s_nvm_path, MAX_PATH - 1, L"%ls%ls", exe_path, L"sim_nvm.bin");
            s_nvm_path[MAX_PATH - 1] = L'\0';
            return;
        }
    }
    wcscpy(s_nvm_path, L"sim_nvm.bin");
}

static void nvm_load_file(void)
{
    FILE *fp;
    memset(&s_nvm, 0, sizeof(s_nvm));
    s_nvm.magic = NVM_FILE_MAGIC;
    fp = _wfopen(s_nvm_path, L"rb");
    if (fp) {
        sim_nvm_file_t tmp;
        if (fread(&tmp, 1U, sizeof(tmp), fp) == sizeof(tmp) && tmp.magic == NVM_FILE_MAGIC) {
            s_nvm = tmp;
        }
        fclose(fp);
    }
}

static void nvm_save_file(void)
{
    FILE *fp = _wfopen(s_nvm_path, L"wb");
    if (fp) {
        s_nvm.magic = NVM_FILE_MAGIC;
        fwrite(&s_nvm, 1U, sizeof(s_nvm), fp);
        fclose(fp);
    }
}

/* ----------------------------------------------------------------------------
 * Drivers/bsp_port.h 硬件抽象层全部接口实现
 * ---------------------------------------------------------------------------- */
uint32_t dy_port_millis(void)
{
    return s_sim_ms;
}

void dy_port_delay_ms(uint32_t ms)
{
    s_sim_ms += ms;
}

void dy_port_lcd_init(void)
{
    memset(s_fb, 0, sizeof(s_fb));
}

void dy_port_lcd_set_brightness(uint8_t pct)
{
    s_lcd_bright = pct;
}

void dy_port_lcd_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    s_win_x0 = x0; s_win_y0 = y0;
    s_win_x1 = x1; s_win_y1 = y1;
    s_cur_x  = x0; s_cur_y  = y0;
}

void dy_port_lcd_push_pixels(const uint16_t *rgb565, uint32_t count)
{
    uint32_t i;
    for (i = 0UL; i < count; i++) {
        if (s_cur_x < DY_LCD_W && s_cur_y < DY_LCD_H) {
            s_fb[(uint32_t)s_cur_y * DY_LCD_W + s_cur_x] = rgb565[i];
        }
        s_cur_x++;
        if (s_cur_x > s_win_x1) {
            s_cur_x = s_win_x0;
            s_cur_y++;
            if (s_cur_y > s_win_y1) {
                s_cur_y = s_win_y0;
            }
        }
    }
}

uint8_t dy_port_tc_read_raw(uint8_t ch, uint32_t *raw_out)
{
    double t = s_temp_c;
    int16_t q4;
    if (!raw_out) {
        return 0U;
    }
    if (ch == 0U && s_tc1_fault) {
        *raw_out = 0xFFFFFFFFUL;
        return 1U;
    }
    if (ch == 1U && s_tc2_dev) {
        t += 45.0;
    }
    q4 = (int16_t)(t * 4.0);
    *raw_out = (((uint32_t)(uint16_t)q4 & 0x3FFFUL) << 18) | ((25UL * 16UL) << 4);
    return 1U;
}

int16_t dy_port_enc_get_delta(void)
{
    int16_t d = s_enc_delta;
    s_enc_delta = 0;
    return d;
}

void dy_port_read_inputs(dy_raw_inputs_t *in)
{
    memset(in, 0, sizeof(*in));
    in->enc_sw    = (uint8_t)((s_btn_enc_ms > 0U || s_key_enc_held) ? 1U : 0U);
    in->btn_start = (uint8_t)(s_btn_start_ms > 0U ? 1U : 0U);
    in->btn_stop  = (uint8_t)(s_btn_stop_ms > 0U ? 1U : 0U);
    in->door_open = s_door_open;
    in->estop     = s_estop;
    in->ovp       = s_ovp;
}

void dy_port_set_ssr(uint8_t on)       { s_ssr_out  = on ? 1U : 0U; }
void dy_port_set_contactor(uint8_t on) { s_cont_out = on ? 1U : 0U; }
void dy_port_set_lamps(uint8_t g, uint8_t y, uint8_t r)
{
    s_lamp_g = g ? 1U : 0U;
    s_lamp_y = y ? 1U : 0U;
    s_lamp_r = r ? 1U : 0U;
}

void dy_port_set_buzzer_tone(uint16_t freq_hz, uint8_t vol_pct)
{
    s_buzz_freq = freq_hz;
    s_buzz_vol  = vol_pct;
}

uint8_t dy_port_nvm_read(uint8_t slot, void *buf, uint32_t len)
{
    if (slot > 2U || !s_nvm.valid[slot] || len > 2048UL || !buf) {
        return 0U;
    }
    memcpy(buf, s_nvm.pages[slot], len);
    return 1U;
}

uint8_t dy_port_nvm_write(uint8_t slot, const void *buf, uint32_t len)
{
    if (slot > 2U || len > 2048UL || !buf) {
        return 0U;
    }
    memcpy(s_nvm.pages[slot], buf, len);
    s_nvm.valid[slot] = 1U;
    nvm_save_file();
    return 1U;
}

void dy_port_wdg_init(void) {}
void dy_port_wdg_feed(void) {}

/* ----------------------------------------------------------------------------
 * 炉膛热力学模型 & 非阻塞蜂鸣器线程
 * ---------------------------------------------------------------------------- */
static void step_plant_1s(uint16_t out_permille)
{
    const double K = 0.8;
    const double L = K / 1975.0;
    double u = (double)out_permille / 1000.0;
    s_temp_c += ((s_heater_fail ? 0.0 : K * u) -
                 L * (s_door_open ? 3.0 : 1.0) * (s_temp_c - 25.0));
    if (s_temp_c < 20.0) {
        s_temp_c = 20.0;
    }
}

static DWORD WINAPI buzzer_worker(LPVOID arg)
{
    (void)arg;
    while (InterlockedCompareExchange(&s_audio_quit, 0L, 0L) == 0L) {
        uint16_t f = s_buzz_freq;
        uint8_t  v = s_buzz_vol;
        if (InterlockedCompareExchange(&s_audio_en, 0L, 0L) != 0L && f >= 100U && v > 0U) {
            Beep(f, 50U);
        } else {
            Sleep(20U);
        }
    }
    return 0UL;
}

/* ----------------------------------------------------------------------------
 * 主控+画面步进与交互输入辅助
 * ---------------------------------------------------------------------------- */
static void drain_events_to_ui(void)
{
    dy_event_t evt;
    while (dy_ctrl_pop_event(&evt)) {
        dy_ui_handle_event(&evt);
    }
}

static void inject_ui_event(dy_evt_type_t type, int16_t delta)
{
    dy_event_t evt;
    evt.type  = type;
    evt.delta = delta;
    evt.accel = 1U;
    dy_ui_handle_event(&evt);
    dy_ui_render(0U);
    if (s_hwnd) {
        InvalidateRect(s_hwnd, NULL, FALSE);
    }
}

static void update_speed_buttons(void)
{
    HWND h;
    if (!s_hwnd) {
        return;
    }
    h = GetDlgItem(s_hwnd, IDC_BTN_SPD_1);
    if (h) SetWindowTextW(h, (s_speed == 1U)   ? L"[1x] 实时" : L"1x 实时");
    h = GetDlgItem(s_hwnd, IDC_BTN_SPD_10);
    if (h) SetWindowTextW(h, (s_speed == 10U)  ? L"[10x]"     : L"10x");
    h = GetDlgItem(s_hwnd, IDC_BTN_SPD_60);
    if (h) SetWindowTextW(h, (s_speed == 60U)  ? L"[60x]"     : L"60x");
    h = GetDlgItem(s_hwnd, IDC_BTN_SPD_300);
    if (h) SetWindowTextW(h, (s_speed == 300U) ? L"[300x]"    : L"300x");
}

static void sim_tick_frame(void)
{
    DWORD now = GetTickCount();
    DWORD dt_dw = now - s_last_tick;
    uint32_t dt_ms;
    uint32_t sub;

    s_last_tick = now;
    dt_ms = (dt_dw > 50UL) ? 50UL : (uint32_t)dt_dw;
    if (dt_ms < 5UL) {
        dt_ms = 5UL;
    }

    /* 1. 按真实毫秒节拍走完输入去抖、长按、按键事件、指示灯闪烁与 SSR 调功窗口 */
    for (sub = 0UL; sub + 5UL <= dt_ms; sub += 5UL) {
        uint8_t k;
        for (k = 0U; k < 5U; k++) {
            s_sim_ms++;
            dy_ctrl_isr_1ms();
        }
        if (s_btn_enc_ms > 5U) { s_btn_enc_ms -= 5U; } else { s_btn_enc_ms = 0U; }
        if (s_btn_start_ms > 5U) { s_btn_start_ms -= 5U; } else { s_btn_start_ms = 0U; }
        if (s_btn_stop_ms > 5U) { s_btn_stop_ms -= 5U; } else { s_btn_stop_ms = 0U; }
        dy_ctrl_poll();
        drain_events_to_ui();
    }

    /* 2. 1x 实时热力学步进 */
    s_plant_1x_acc += (double)dt_ms;
    while (s_plant_1x_acc >= 1000.0) {
        s_plant_1x_acc -= 1000.0;
        step_plant_1s(g_dy.out_permille);
    }

    /* 3. N 倍速仅加速炉膛热力学与运行工艺步进（绝不篡改 s_sim_ms 实时输入/长按/消抖时钟！） */
    if (s_speed > 1U) {
        int steps = 0;
        s_fast_sec_acc += (double)dt_ms * (double)(s_speed - 1U) / 1000.0;
        while (s_fast_sec_acc >= 1.0 && steps < 12) {
            s_fast_sec_acc -= 1.0;
            steps++;
            step_plant_1s(g_dy.out_permille);
            dy_ctrl_sim_sample_tc();
            if (g_dy.running && !g_dy.paused && !g_dy.wait_confirm &&
                !g_dy.done && g_dy.alarm == DY_ALARM_NONE) {
                dy_ctrl_sim_step_1s();
                if (g_dy.wait_confirm || g_dy.done || g_dy.alarm != DY_ALARM_NONE) {
                    s_fast_sec_acc = 0.0;
                    break;
                }
            }
        }
    }

    dy_ui_render(0U);

    if (s_hwnd) {
        RECT r_lcd = { LCD_X - 4, LCD_Y - 4, LCD_X + LCD_VIEW_W + 4, LCD_Y + LCD_VIEW_H + 4 };
        RECT r_tel = { PANEL_X, 12, PANEL_X + PANEL_W, 148 };
        InvalidateRect(s_hwnd, &r_lcd, FALSE);
        InvalidateRect(s_hwnd, &r_tel, FALSE);
    }
}

/* ----------------------------------------------------------------------------
 * 绘图辅助：RGB565 -> 32位 ARGB（按屏幕亮度缩放）+ 右侧遥测与三色灯卡片
 * ---------------------------------------------------------------------------- */
static void update_lcd_dib(void)
{
    uint32_t i;
    uint32_t scale = (s_lcd_bright == 0U) ? 0UL : (18UL + ((uint32_t)s_lcd_bright * 82UL) / 100UL);
    for (i = 0UL; i < (uint32_t)DY_LCD_W * DY_LCD_H; i++) {
        uint16_t c = s_fb[i];
        uint32_t r = (((c >> 11) & 0x1FU) * 255UL + 15UL) / 31UL;
        uint32_t g = (((c >> 5)  & 0x3FU) * 255UL + 31UL) / 63UL;
        uint32_t b = ((c & 0x1FU) * 255UL + 15UL) / 31UL;
        r = (r * scale) / 100UL;
        g = (g * scale) / 100UL;
        b = (b * scale) / 100UL;
        s_argb[i] = (r << 16) | (g << 8) | b;
    }
}

static void draw_led(HDC hdc, int cx, int cy, int r, COLORREF on_col, COLORREF off_col,
                     uint8_t is_on, const WCHAR *lbl)
{
    HBRUSH br = CreateSolidBrush(is_on ? on_col : off_col);
    HPEN pen = CreatePen(PS_SOLID, 1, is_on ? RGB(230, 237, 243) : RGB(48, 60, 74));
    HGDIOBJ old_b = SelectObject(hdc, br);
    HGDIOBJ old_p = SelectObject(hdc, pen);
    RECT tr;

    Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
    SelectObject(hdc, old_b);
    SelectObject(hdc, old_p);
    DeleteObject(br);
    DeleteObject(pen);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, is_on ? RGB(230, 237, 243) : RGB(130, 145, 160));
    SelectObject(hdc, s_font_ui);
    tr.left = cx - 22; tr.right = cx + 22; tr.top = cy + r + 4; tr.bottom = cy + r + 22;
    DrawTextW(hdc, lbl, -1, &tr, DT_CENTER | DT_SINGLELINE);
}

static void draw_card_box(HDC hdc, int x, int y, int w, int h, const WCHAR *title)
{
    HBRUSH br = CreateSolidBrush(RGB(20, 28, 36));
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(42, 55, 68));
    HGDIOBJ old_b = SelectObject(hdc, br);
    HGDIOBJ old_p = SelectObject(hdc, pen);
    RECT tr;

    RoundRect(hdc, x, y, x + w, y + h, 8, 8);
    SelectObject(hdc, old_b);
    SelectObject(hdc, old_p);
    DeleteObject(br);
    DeleteObject(pen);

    if (title) {
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(20, 200, 200));
        SelectObject(hdc, s_font_bold);
        tr.left = x + 10; tr.right = x + w - 10; tr.top = y + 7; tr.bottom = y + 26;
        DrawTextW(hdc, title, -1, &tr, DT_LEFT | DT_SINGLELINE);
    }
}

static void paint_window(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc;
    HDC mem_dc;
    HBITMAP mem_bmp, old_bmp;
    BITMAPINFO bmi;
    RECT tr;
    WCHAR wbuf[128];

    GetClientRect(hwnd, &rc);
    mem_dc  = CreateCompatibleDC(hdc);
    mem_bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
    old_bmp = (HBITMAP)SelectObject(mem_dc, mem_bmp);

    /* 背景与 LCD 边框 */
    FillRect(mem_dc, &rc, s_br_bg);
    {
        HBRUSH bz = CreateSolidBrush(RGB(10, 14, 18));
        HPEN bp = CreatePen(PS_SOLID, 2, RGB(38, 49, 61));
        HGDIOBJ ob = SelectObject(mem_dc, bz);
        HGDIOBJ op = SelectObject(mem_dc, bp);
        RoundRect(mem_dc, LCD_X - 4, LCD_Y - 4, LCD_X + LCD_VIEW_W + 4, LCD_Y + LCD_VIEW_H + 4, 8, 8);
        SelectObject(mem_dc, ob);
        SelectObject(mem_dc, op);
        DeleteObject(bz);
        DeleteObject(bp);
    }

    /* 绘制 480x320 LCD (1.5x -> 720x480) */
    update_lcd_dib();
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = DY_LCD_W;
    bmi.bmiHeader.biHeight      = -(LONG)DY_LCD_H;
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(mem_dc, COLORONCOLOR);
    StretchDIBits(mem_dc, LCD_X, LCD_Y, LCD_VIEW_W, LCD_VIEW_H,
                  0, 0, DY_LCD_W, DY_LCD_H, s_argb, &bmi, DIB_RGB_COLORS, SRCCOPY);

    /* 底部快捷键提示条 */
    SetBkMode(mem_dc, TRANSPARENT);
    SetTextColor(mem_dc, RGB(126, 140, 154));
    SelectObject(mem_dc, s_font_ui);
    tr.left = 14; tr.right = 740; tr.top = 554; tr.bottom = 578;
    DrawTextW(mem_dc,
              L"快捷键：鼠标滚轮/上下方向键=旋钮转动   Enter/空格=确认(长按0.7s返回)   右键/Esc=返回   F5=启动   F6=停止",
              -1, &tr, DT_LEFT | DT_SINGLELINE);

    /* 右侧 Card 1: 实时状态与指示灯 */
    draw_card_box(mem_dc, PANEL_X, 12, PANEL_W, 136, L"实时硬件状态 & 三色塔灯");
    draw_led(mem_dc, PANEL_X + 32,  52, 9, RGB(61, 220, 132),  RGB(20, 50, 35),  s_lamp_g, L"绿灯");
    draw_led(mem_dc, PANEL_X + 82,  52, 9, RGB(255, 212, 59),  RGB(60, 50, 15),  s_lamp_y, L"黄灯");
    draw_led(mem_dc, PANEL_X + 132, 52, 9, RGB(255, 77, 79),   RGB(60, 20, 22),  s_lamp_r, L"红灯");
    draw_led(mem_dc, PANEL_X + 186, 52, 9, RGB(255, 138, 61),  RGB(55, 32, 16),  s_ssr_out, L"SSR");
    draw_led(mem_dc, PANEL_X + 238, 52, 9, RGB(20, 200, 200),  RGB(16, 48, 52),  s_cont_out, L"接触器");

    SelectObject(mem_dc, s_font_mono);
    SetTextColor(mem_dc, RGB(230, 237, 243));
    _snwprintf(wbuf, 127, L"真实炉温: %5.1f ℃   功率: %u.%ukW (%u%%)",
               s_temp_c, (unsigned)(g_dy.power_w / 1000U),
               (unsigned)((g_dy.power_w % 1000U) / 100U),
               (unsigned)((g_dy.out_permille + 5U) / 10U));
    tr.left = PANEL_X + 10; tr.right = PANEL_X + PANEL_W - 10; tr.top = 92; tr.bottom = 112;
    DrawTextW(mem_dc, wbuf, -1, &tr, DT_LEFT | DT_SINGLELINE);

    SetTextColor(mem_dc, (s_buzz_freq > 0U && s_buzz_vol > 0U) ? RGB(255, 176, 32) : RGB(130, 145, 160));
    _snwprintf(wbuf, 127, L"背光: %3u%%   蜂鸣: %uHz (%u%%)",
               (unsigned)s_lcd_bright, (unsigned)s_buzz_freq, (unsigned)s_buzz_vol);
    tr.top = 116; tr.bottom = 138;
    DrawTextW(mem_dc, wbuf, -1, &tr, DT_LEFT | DT_SINGLELINE);

    /* 右侧 Card 2/3/4 外框 */
    draw_card_box(mem_dc, PANEL_X, 156, PANEL_W, 130, L"仿真速度 & 快速试验");
    draw_card_box(mem_dc, PANEL_X, 294, PANEL_W, 188, L"外部开关与硬件故障注入");
    draw_card_box(mem_dc, PANEL_X, 490, PANEL_W, 84,  L"掉电与虚拟 Flash (sim_nvm.bin)");

    BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem_dc, 0, 0, SRCCOPY);
    SelectObject(mem_dc, old_bmp);
    DeleteObject(mem_bmp);
    DeleteDC(mem_dc);
    EndPaint(hwnd, &ps);
}

/* ----------------------------------------------------------------------------
 * Win32 窗口创建与事件处理
 * ---------------------------------------------------------------------------- */
static HWND add_ctrl(const WCHAR *cls, const WCHAR *txt, DWORD style,
                     int x, int y, int w, int h, int id)
{
    HWND c = CreateWindowW(cls, txt, WS_CHILD | WS_VISIBLE | style,
                           x, y, w, h, s_hwnd, (HMENU)(INT_PTR)id, NULL, NULL);
    if (c && s_font_ui) {
        SendMessageW(c, WM_SETFONT, (WPARAM)s_font_ui, TRUE);
    }
    return c;
}

static void sync_fault_checkboxes(void)
{
    SendMessageW(GetDlgItem(s_hwnd, IDC_CHK_DOOR),        BM_SETCHECK, s_door_open   ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(GetDlgItem(s_hwnd, IDC_CHK_ESTOP),       BM_SETCHECK, s_estop       ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(GetDlgItem(s_hwnd, IDC_CHK_OVP),         BM_SETCHECK, s_ovp         ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(GetDlgItem(s_hwnd, IDC_CHK_TC1_FAIL),    BM_SETCHECK, s_tc1_fault   ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(GetDlgItem(s_hwnd, IDC_CHK_TC2_DEV),     BM_SETCHECK, s_tc2_dev     ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(GetDlgItem(s_hwnd, IDC_CHK_HEATER_FAIL), BM_SETCHECK, s_heater_fail ? BST_CHECKED : BST_UNCHECKED, 0);
}

static void handle_mouse_wheel(short zdelta)
{
    int detents = zdelta / WHEEL_DELTA;
    if (detents == 0) {
        detents = (zdelta > 0) ? 1 : -1;
    }
    /* 向上滚动对应菜单上移(-1)或调大? 用户习惯滚轮往下滚动=菜单往下选(+1) */
    s_enc_delta = (int16_t)(s_enc_delta - detents);
}

static void handle_key_event(WPARAM vk, LPARAM lParam, uint8_t is_down)
{
    uint8_t was_down = (uint8_t)((lParam & 0x40000000L) != 0L);

    if (vk == VK_RETURN || vk == VK_SPACE) {
        s_key_enc_held = is_down;
        return;
    }
    if (!is_down) {
        return;
    }
    switch (vk) {
    case VK_UP:
    case VK_LEFT:
        s_enc_delta--;
        break;
    case VK_DOWN:
    case VK_RIGHT:
        s_enc_delta++;
        break;
    case VK_ESCAPE:
    case VK_BACK:
        if (!was_down) inject_ui_event(DY_EVT_ENC_LONG, 0);
        break;
    case VK_F5:
    case 'S':
        if (!was_down) s_btn_start_ms = 60U;
        break;
    case VK_F6:
    case 'X':
        if (!was_down) s_btn_stop_ms = 60U;
        break;
    case '1': s_speed = 1U;   update_speed_buttons(); break;
    case '2': s_speed = 10U;  update_speed_buttons(); break;
    case '3': s_speed = 60U;  update_speed_buttons(); break;
    case '4': s_speed = 300U; update_speed_buttons(); break;
    default:
        break;
    }
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
    case WM_CREATE:
        s_hwnd = hwnd;
        s_font_ui   = CreateFontW(-14, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                  DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
        s_font_bold = CreateFontW(-14, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                  DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
        s_font_mono = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                  FIXED_PITCH | FF_MODERN, L"Consolas");
        s_br_bg   = CreateSolidBrush(RGB(13, 18, 23));
        s_br_card = CreateSolidBrush(RGB(20, 28, 36));

        /* 底部编码器与按键实操按钮 */
        add_ctrl(L"BUTTON", L"↺ 左转 (↑)",     BS_PUSHBUTTON, 14,  510, 112, 36, IDC_BTN_ENC_L);
        add_ctrl(L"BUTTON", L"↻ 右转 (↓)",     BS_PUSHBUTTON, 134, 510, 112, 36, IDC_BTN_ENC_R);
        add_ctrl(L"BUTTON", L"● 旋钮按 (Enter)", BS_PUSHBUTTON, 254, 510, 126, 36, IDC_BTN_ENC_OK);
        add_ctrl(L"BUTTON", L"◀ 返回 (Esc)",   BS_PUSHBUTTON, 388, 510, 112, 36, IDC_BTN_BACK);
        add_ctrl(L"BUTTON", L"▶ 启动 (F5)",    BS_PUSHBUTTON, 508, 510, 110, 36, IDC_BTN_START);
        add_ctrl(L"BUTTON", L"■ 停止 (F6)",    BS_PUSHBUTTON, 626, 510, 112, 36, IDC_BTN_STOP);

        /* 右侧 Card 2: 速度与温度快捷操作 */
        add_ctrl(L"BUTTON", L"[1x] 实时", BS_PUSHBUTTON, PANEL_X + 10,  186, 78, 28, IDC_BTN_SPD_1);
        add_ctrl(L"BUTTON", L"10x",       BS_PUSHBUTTON, PANEL_X + 94,  186, 52, 28, IDC_BTN_SPD_10);
        add_ctrl(L"BUTTON", L"60x",       BS_PUSHBUTTON, PANEL_X + 152, 186, 54, 28, IDC_BTN_SPD_60);
        add_ctrl(L"BUTTON", L"300x",      BS_PUSHBUTTON, PANEL_X + 212, 186, 52, 28, IDC_BTN_SPD_300);

        add_ctrl(L"BUTTON", L"一键冷却到 25℃", BS_PUSHBUTTON, PANEL_X + 10,  222, 124, 28, IDC_BTN_COOL_25);
        add_ctrl(L"BUTTON", L"模拟超温 1045℃", BS_PUSHBUTTON, PANEL_X + 140, 222, 124, 28, IDC_BTN_HEAT_1045);
        add_ctrl(L"BUTTON", L"启用蜂鸣器声音反馈 (PC Beep)", BS_AUTOCHECKBOX,
                 PANEL_X + 12, 256, 250, 22, IDC_CHK_AUDIO);
        SendMessageW(GetDlgItem(hwnd, IDC_CHK_AUDIO), BM_SETCHECK, BST_CHECKED, 0);

        /* 右侧 Card 3: 外部开关与硬件故障注入 */
        add_ctrl(L"BUTTON", L"炉门打开（运行中暂停/禁止启动）", BS_AUTOCHECKBOX, PANEL_X + 12, 322, 252, 22, IDC_CHK_DOOR);
        add_ctrl(L"BUTTON", L"急停按下（立即锁死 E05）",         BS_AUTOCHECKBOX, PANEL_X + 12, 348, 252, 22, IDC_CHK_ESTOP);
        add_ctrl(L"BUTTON", L"独立超温表动作（锁死 E06）",       BS_AUTOCHECKBOX, PANEL_X + 12, 374, 252, 22, IDC_CHK_OVP);
        add_ctrl(L"BUTTON", L"主热电偶断线（0.75秒报 E02）",     BS_AUTOCHECKBOX, PANEL_X + 12, 400, 252, 22, IDC_CHK_TC1_FAIL);
        add_ctrl(L"BUTTON", L"监视偶偏差 +45℃（5秒报 E03）",     BS_AUTOCHECKBOX, PANEL_X + 12, 426, 252, 22, IDC_CHK_TC2_DEV);
        add_ctrl(L"BUTTON", L"加热丝断路（10分无升温报 E04）",   BS_AUTOCHECKBOX, PANEL_X + 12, 452, 252, 22, IDC_CHK_HEATER_FAIL);

        /* 右侧 Card 4: 断电与清库 */
        add_ctrl(L"BUTTON", L"模拟断电重启",       BS_PUSHBUTTON, PANEL_X + 10,  526, 124, 34, IDC_BTN_REBOOT);
        add_ctrl(L"BUTTON", L"清空 Flash 恢复出厂", BS_PUSHBUTTON, PANEL_X + 140, 526, 124, 34, IDC_BTN_WIPE_NVM);

        update_speed_buttons();
        SetTimer(hwnd, TIMER_UI_ID, TIMER_UI_MS, NULL);
        return 0;

    case WM_CTLCOLORSTATIC: {
        HDC hdcStatic = (HDC)wParam;
        SetTextColor(hdcStatic, RGB(220, 230, 240));
        SetBkColor(hdcStatic, RGB(20, 28, 36));
        return (LRESULT)s_br_card;
    }

    case WM_COMMAND: {
        int id = LOWORD(wParam);
        switch (id) {
        case IDC_BTN_ENC_L:  s_enc_delta--; break;
        case IDC_BTN_ENC_R:  s_enc_delta++; break;
        case IDC_BTN_ENC_OK: s_btn_enc_ms = 60U; break;
        case IDC_BTN_BACK:   inject_ui_event(DY_EVT_ENC_LONG, 0); break;
        case IDC_BTN_START:  s_btn_start_ms = 60U; break;
        case IDC_BTN_STOP:   s_btn_stop_ms  = 60U; break;

        case IDC_BTN_SPD_1:   s_speed = 1U;   update_speed_buttons(); break;
        case IDC_BTN_SPD_10:  s_speed = 10U;  update_speed_buttons(); break;
        case IDC_BTN_SPD_60:  s_speed = 60U;  update_speed_buttons(); break;
        case IDC_BTN_SPD_300: s_speed = 300U; update_speed_buttons(); break;

        case IDC_BTN_COOL_25:
            s_temp_c = 25.0;
            dy_ctrl_sim_sample_tc();
            break;
        case IDC_BTN_HEAT_1045:
            s_temp_c = 1045.0;
            dy_ctrl_sim_sample_tc();
            break;
        case IDC_CHK_AUDIO:
            InterlockedExchange(&s_audio_en,
                                (SendMessageW((HWND)lParam, BM_GETCHECK, 0, 0) == BST_CHECKED) ? 1L : 0L);
            break;

        case IDC_CHK_DOOR:
            s_door_open = (SendMessageW((HWND)lParam, BM_GETCHECK, 0, 0) == BST_CHECKED) ? 1U : 0U;
            break;
        case IDC_CHK_ESTOP:
            s_estop = (SendMessageW((HWND)lParam, BM_GETCHECK, 0, 0) == BST_CHECKED) ? 1U : 0U;
            break;
        case IDC_CHK_OVP:
            s_ovp = (SendMessageW((HWND)lParam, BM_GETCHECK, 0, 0) == BST_CHECKED) ? 1U : 0U;
            break;
        case IDC_CHK_TC1_FAIL:
            s_tc1_fault = (SendMessageW((HWND)lParam, BM_GETCHECK, 0, 0) == BST_CHECKED) ? 1U : 0U;
            break;
        case IDC_CHK_TC2_DEV:
            s_tc2_dev = (SendMessageW((HWND)lParam, BM_GETCHECK, 0, 0) == BST_CHECKED) ? 1U : 0U;
            break;
        case IDC_CHK_HEATER_FAIL:
            s_heater_fail = (SendMessageW((HWND)lParam, BM_GETCHECK, 0, 0) == BST_CHECKED) ? 1U : 0U;
            break;

        case IDC_BTN_REBOOT:
            dy_ctrl_save_settings_if_dirty();
            nvm_load_file();
            dy_port_lcd_init();
            dy_ctrl_init();
            dy_ui_init();
            dy_ui_render(1U);
            InvalidateRect(hwnd, NULL, FALSE);
            break;

        case IDC_BTN_WIPE_NVM:
            memset(&s_nvm, 0, sizeof(s_nvm));
            s_nvm.magic = NVM_FILE_MAGIC;
            nvm_save_file();
            s_temp_c      = 25.0;
            s_door_open   = 0U;
            s_estop       = 0U;
            s_ovp         = 0U;
            s_tc1_fault   = 0U;
            s_tc2_dev     = 0U;
            s_heater_fail = 0U;
            sync_fault_checkboxes();
            dy_port_lcd_init();
            dy_ctrl_init();
            dy_ui_init();
            dy_ctrl_toast("已清空虚拟Flash并恢复出厂");
            dy_ui_render(1U);
            InvalidateRect(hwnd, NULL, FALSE);
            break;

        default:
            break;
        }
        SetFocus(hwnd);
        return 0;
    }

    case WM_LBUTTONDOWN:
        SetFocus(hwnd);
        return 0;

    case WM_KILLFOCUS:
        s_key_enc_held = 0U;
        return 0;

    case WM_RBUTTONDOWN:
        SetFocus(hwnd);
        inject_ui_event(DY_EVT_ENC_LONG, 0);
        return 0;

    case WM_TIMER:
        if (wParam == TIMER_UI_ID) {
            sim_tick_frame();
        }
        return 0;

    case WM_PAINT:
        paint_window(hwnd);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_DESTROY:
        KillTimer(hwnd, TIMER_UI_ID);
        dy_ctrl_save_settings_if_dirty();
        InterlockedExchange(&s_audio_quit, 1L);
        if (s_audio_thread) {
            WaitForSingleObject(s_audio_thread, 500UL);
            CloseHandle(s_audio_thread);
            s_audio_thread = NULL;
        }
        if (s_font_ui)   DeleteObject(s_font_ui);
        if (s_font_bold) DeleteObject(s_font_bold);
        if (s_font_mono) DeleteObject(s_font_mono);
        if (s_br_bg)     DeleteObject(s_br_bg);
        if (s_br_card)   DeleteObject(s_br_card);
        PostQuitMessage(0);
        return 0;

    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmdLine, int nShow)
{
    WNDCLASSW wc;
    RECT wr = { 0, 0, SIM_WIN_W, SIM_WIN_H };
    MSG msg;
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;

    (void)hPrev;
    (void)lpCmdLine;

    init_nvm_path();
    nvm_load_file();
    dy_port_lcd_init();
    dy_ctrl_init();
    dy_ui_init();
    dy_ui_render(1U);

    if (wcsstr(GetCommandLineW(), L"--smoke-test") != NULL) {
        int k;
        for (k = 0; k < 30; k++) {
            s_sim_ms += 20UL;
            dy_ctrl_poll();
            drain_events_to_ui();
            dy_ui_render(0U);
        }
        if (dy_ui_current_screen() != DY_SCR_HOME || s_fb[0] == 0xFFFFU) {
            return 1;
        }
        /* 验证在 300x 加速下短按旋钮不会误判成 0.7 秒长按，仍可正常进入页面 */
        s_speed      = 300U;
        s_btn_enc_ms = 60U;
        s_last_tick  = GetTickCount() - 20UL;
        for (k = 0; k < 12; k++) {
            s_last_tick = GetTickCount() - 16UL;
            sim_tick_frame();
        }
        return (dy_ui_current_screen() == DY_SCR_AUTO) ? 0 : 1;
    }

    s_last_tick = GetTickCount();
    s_audio_thread = CreateThread(NULL, 0U, buzzer_worker, NULL, 0UL, NULL);

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc   = wnd_proc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = L"DanyuFurnaceSimWnd";
    RegisterClassW(&wc);

    AdjustWindowRect(&wr, style, FALSE);
    s_hwnd = CreateWindowW(wc.lpszClassName,
                           L"郸宇机械 淬火炉 — PC 实操交互模拟器 (100% 真实固件源码)",
                           style, CW_USEDEFAULT, CW_USEDEFAULT,
                           wr.right - wr.left, wr.bottom - wr.top,
                           NULL, NULL, hInst, NULL);
    if (!s_hwnd) {
        return 1;
    }

    ShowWindow(s_hwnd, nShow);
    UpdateWindow(s_hwnd);
    SetFocus(s_hwnd);

    while (GetMessageW(&msg, NULL, 0U, 0U) > 0) {
        if (msg.message == WM_MOUSEWHEEL) {
            handle_mouse_wheel((short)HIWORD(msg.wParam));
            continue;
        }
        if (msg.message == WM_KEYDOWN || msg.message == WM_KEYUP) {
            handle_key_event(msg.wParam, msg.lParam, (msg.message == WM_KEYDOWN) ? 1U : 0U);
            if (msg.wParam == VK_UP || msg.wParam == VK_DOWN ||
                msg.wParam == VK_LEFT || msg.wParam == VK_RIGHT ||
                msg.wParam == VK_RETURN || msg.wParam == VK_SPACE ||
                msg.wParam == VK_ESCAPE || msg.wParam == VK_BACK ||
                msg.wParam == VK_F5 || msg.wParam == VK_F6) {
                continue;
            }
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return (int)msg.wParam;
}
