/* ============================================================================
 * 模块名称：PC 端电脑仿真硬件桩实现（sim/bsp_sim.c）
 * 模块职责：实现 Drivers/bsp_port.h 全部接口，支持导出 480x320 PPM 画面用于界面验收
 * ============================================================================ */
#include "bsp_port.h"
#include "bsp_pins.h"
#include "bsp_sim.h"
#include <stdio.h>
#include <string.h>

static uint16_t g_fb[DY_LCD_W * DY_LCD_H];
static uint16_t s_win_x0 = 0U, s_win_y0 = 0U, s_win_x1 = 0U, s_win_y1 = 0U;
static uint16_t s_cur_x = 0U, s_cur_y = 0U;

static uint32_t s_ms = 0UL;
static double   s_temp_c = 25.0;
static uint8_t  s_door = 0U;
static uint8_t  s_tc_fault = 0U;
static uint8_t  s_estop = 0U;
static uint8_t  s_ovp = 0U;
static uint8_t  s_hfail = 0U;

static uint8_t  s_nvm[3][2048];
static uint8_t  s_nvm_valid[3] = {0U, 0U, 0U};

void sim_set_ms(uint32_t ms) { s_ms = ms; }
void sim_advance_ms(uint32_t delta_ms) { s_ms += delta_ms; }
void sim_set_temp_c(double temp_c) { s_temp_c = temp_c; }
double sim_get_temp_c(void) { return s_temp_c; }
void sim_set_door(uint8_t open) { s_door = open; }
void sim_set_tc_fault(uint8_t fault) { s_tc_fault = fault; }
void sim_set_estop(uint8_t on) { s_estop = on; }
void sim_set_ovp(uint8_t on) { s_ovp = on; }
void sim_set_heater_fail(uint8_t fail) { s_hfail = fail; }

void sim_step_plant_1s(uint16_t out_permille)
{
    const double K = 0.8;
    const double L = K / 1975.0;
    double u = (double)out_permille / 1000.0;
    s_temp_c += ((s_hfail ? 0.0 : K * u) - L * (s_door ? 3.0 : 1.0) * (s_temp_c - 25.0));
}

uint32_t dy_port_millis(void) { return s_ms; }
void dy_port_delay_ms(uint32_t ms) { s_ms += ms; }

void dy_port_lcd_init(void)
{
    memset(g_fb, 0, sizeof(g_fb));
}

static uint8_t  s_bright = 80U;
static uint16_t s_buzz_freq = 0U;
static uint8_t  s_buzz_vol = 0U;

void dy_port_lcd_set_brightness(uint8_t pct) { s_bright = pct; (void)s_bright; }

void dy_port_lcd_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    s_win_x0 = x0; s_win_y0 = y0; s_win_x1 = x1; s_win_y1 = y1;
    s_cur_x = x0; s_cur_y = y0;
}

void dy_port_lcd_push_pixels(const uint16_t *rgb565, uint32_t count)
{
    uint32_t i;
    for (i = 0UL; i < count; i++) {
        if (s_cur_x < DY_LCD_W && s_cur_y < DY_LCD_H) {
            g_fb[(uint32_t)s_cur_y * DY_LCD_W + s_cur_x] = rgb565[i];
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
    int16_t q4;
    if (ch == 0U && s_tc_fault) {
        *raw_out = 0xFFFFFFFFUL;
        return 1U;
    }
    q4 = (int16_t)(s_temp_c * 4.0);
    *raw_out = (((uint32_t)(uint16_t)q4 & 0x3FFFUL) << 18) | ((25UL * 16UL) << 4);
    return 1U;
}

int16_t dy_port_enc_get_delta(void) { return 0; }

void dy_port_read_inputs(dy_raw_inputs_t *in)
{
    memset(in, 0, sizeof(*in));
    in->door_open = s_door;
    in->estop     = s_estop;
    in->ovp       = s_ovp;
}

void dy_port_set_ssr(uint8_t on) { (void)on; }
void dy_port_set_contactor(uint8_t on) { (void)on; }
void dy_port_set_lamps(uint8_t g, uint8_t y, uint8_t r) { (void)g; (void)y; (void)r; }
void dy_port_set_buzzer_tone(uint16_t freq_hz, uint8_t vol_pct)
{
    s_buzz_freq = freq_hz;
    s_buzz_vol  = vol_pct;
    (void)s_buzz_freq;
    (void)s_buzz_vol;
}

uint8_t dy_port_nvm_read(uint8_t slot, void *buf, uint32_t len)
{
    if (slot > 2U || !s_nvm_valid[slot] || len > 2048UL) return 0U;
    memcpy(buf, s_nvm[slot], len);
    return 1U;
}

uint8_t dy_port_nvm_write(uint8_t slot, const void *buf, uint32_t len)
{
    if (slot > 2U || len > 2048UL) return 0U;
    memcpy(s_nvm[slot], buf, len);
    s_nvm_valid[slot] = 1U;
    return 1U;
}

void dy_port_wdg_init(void) {}
void dy_port_wdg_feed(void) {}

uint8_t sim_save_ppm(const char *path)
{
    FILE *fp = fopen(path, "wb");
    uint32_t i;
    if (!fp) return 0U;
    fprintf(fp, "P6\n%u %u\n255\n", (unsigned)DY_LCD_W, (unsigned)DY_LCD_H);
    for (i = 0UL; i < (uint32_t)DY_LCD_W * DY_LCD_H; i++) {
        uint16_t c = g_fb[i];
        uint8_t rgb[3];
        rgb[0] = (uint8_t)((((c >> 11) & 0x1FU) * 255U + 15U) / 31U);
        rgb[1] = (uint8_t)((((c >> 5)  & 0x3FU) * 255U + 31U) / 63U);
        rgb[2] = (uint8_t)(((c & 0x1FU) * 255U + 15U) / 31U);
        fwrite(rgb, 1U, 3U, fp);
    }
    fclose(fp);
    return 1U;
}
