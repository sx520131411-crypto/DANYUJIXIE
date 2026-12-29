/* ============================================================================
 * 模块名称：控制算法与工艺全自动单元测试（sim/test_all.c）
 * 测试覆盖：
 *   - 294 组原有材料+工件与 V8 HTML 演示 100% 一致性（--dump）
 *   - MAX31855 解码 / 64 位体积重量防溢出 / 160 种材料四类工艺与退火规范
 *   - PID 控温 / SSR 斩波 / 主循环卡死保护 / E01~E06 差异报警 / 掉电恢复
 *   - 实测硬度 10~15 次循环学习（尺寸加权、防漂移、MRU 淘汰、Flash 掉电保存）
 * ============================================================================ */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "bsp_pins.h"
#include "app_material.h"
#include "app_learn.h"
#include "app_ctrl.h"
#include "bsp_port.h"

/* 单元测试用轻量模拟硬件接口 */
static uint32_t s_ms = 0UL;
static uint32_t s_tc_raw[2] = { (25U * 4U) << 18, (25U * 4U) << 18 };
static dy_raw_inputs_t s_in;
static uint8_t  s_ssr = 0U, s_cont = 0U, s_lg = 0U, s_ly = 0U, s_lr = 0U;
static uint8_t  s_bright = 0U;
static uint16_t s_buzz_freq = 0U;
static uint8_t  s_buzz_vol = 0U;
static uint16_t s_seen_freqs[8];
static uint8_t  s_seen_cnt = 0U;
static uint8_t s_nvm[3][2048];
static uint8_t s_nvm_valid[3] = {0U, 0U, 0U};
static uint32_t s_nvm_writes[3] = {0UL, 0UL, 0UL};

uint32_t dy_port_millis(void) { return s_ms; }
void dy_port_delay_ms(uint32_t ms) { s_ms += ms; }
void dy_port_lcd_init(void) {}
void dy_port_lcd_set_brightness(uint8_t pct) { s_bright = pct; }
void dy_port_lcd_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{ (void)x0; (void)y0; (void)x1; (void)y1; }
void dy_port_lcd_push_pixels(const uint16_t *rgb565, uint32_t count)
{ (void)rgb565; (void)count; }
uint8_t dy_port_tc_read_raw(uint8_t ch, uint32_t *raw_out)
{ *raw_out = s_tc_raw[ch & 1U]; return 1U; }
int16_t dy_port_enc_get_delta(void) { return 0; }
void dy_port_read_inputs(dy_raw_inputs_t *in) { *in = s_in; }
void dy_port_set_ssr(uint8_t on) { s_ssr = on; }
void dy_port_set_contactor(uint8_t on) { s_cont = on; }
void dy_port_set_lamps(uint8_t g, uint8_t y, uint8_t r) { s_lg = g; s_ly = y; s_lr = r; }
void dy_port_set_buzzer_tone(uint16_t freq_hz, uint8_t vol_pct)
{
    s_buzz_freq = freq_hz;
    s_buzz_vol  = vol_pct;
    if (freq_hz > 0U && s_seen_cnt < 8U) {
        uint8_t k, dup = 0U;
        for (k = 0U; k < s_seen_cnt; k++) {
            if (s_seen_freqs[k] == freq_hz) { dup = 1U; break; }
        }
        if (!dup) {
            s_seen_freqs[s_seen_cnt++] = freq_hz;
        }
    }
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
    s_nvm_writes[slot]++;
    return 1U;
}
void dy_port_wdg_init(void) {}
void dy_port_wdg_feed(void) {}

static uint32_t make_tc_raw(int16_t temp_q4, int16_t cj_q16, uint8_t fault_bits)
{
    uint32_t u = ((uint32_t)(uint16_t)temp_q4 & 0x3FFFUL) << 18;
    uint32_t c = ((uint32_t)(uint16_t)cj_q16 & 0x0FFFUL) << 4;
    uint32_t f = (fault_bits != 0U) ? ((1UL << 16) | (fault_bits & 0x07UL)) : 0UL;
    return u | c | f;
}

static void dump_294_cases(void)
{
    static const dy_auto_cfg_t CASES[3] = {
        { 0U, DY_SHAPE_BLOCK,  60U, 40U, 20U,  30U, 100U,  1U, DY_PROC_QUENCH_TEMPER, 0, 1U, 0, 0U, 0, 0U, 0, 0U, 0U, 0, 0U },
        { 0U, DY_SHAPE_BLOCK, 200U, 80U, 55U,  30U, 100U,  5U, DY_PROC_QT,            0, 1U, 0, 0U, 0, 0U, 0, 0U, 0U, 0, 0U },
        { 0U, DY_SHAPE_ROUND,  60U, 40U, 20U,  35U, 120U,  8U, DY_PROC_QUENCH_TEMPER, 0, 1U, 0, 0U, 0, 0U, 0, 0U, 0U, 0, 0U }
    };
    uint8_t mi, ci;

    for (mi = 0U; mi < 98U; mi++) {
        for (ci = 0U; ci < 3U; ci++) {
            dy_auto_cfg_t a = CASES[ci];
            dy_proc_params_t p;
            uint16_t cool_m;
            int16_t q_hrc;
            a.mat_idx = mi;
            dy_auto_apply_defaults(&a, 0);
            dy_calc_auto_process(&a, 0, &p);
            cool_m = dy_est_cool_min(p.quench_c, p.temper_c);
            q_hrc  = dy_mat_quench_hrc(mi);

            printf("%u,%u,%s,%u,%u,%lu,%u,%d,%u,%d,%u,%u,%d,%d,%u,%d,%d\n",
                   (unsigned)mi, (unsigned)ci, DY_MATS[mi].name,
                   (unsigned)p.geom.d_mm, (unsigned)p.geom.k_x100, (unsigned long)p.geom.weight_g,
                   (unsigned)p.preheat, (int)p.preheat_c, (unsigned)p.preheat_min,
                   (int)p.quench_c, (unsigned)p.quench_min,
                   (unsigned)p.temper_min, (int)p.temper_c, (int)a.target_hrc,
                   (unsigned)cool_m, (int)p.est_hrc, (int)q_hrc);
        }
    }
}

static void test_max31855(void)
{
    dy_tc_reading_t r;

    assert(dy_max31855_decode(0x00000000UL, &r) == 0U && (r.fault_flags & DY_TC_FAULT_BUS));
    assert(dy_max31855_decode(0xFFFFFFFFUL, &r) == 0U && (r.fault_flags & DY_TC_FAULT_BUS));
    assert(dy_max31855_decode(make_tc_raw(25 * 4 + 1, 20 * 16, 0U), &r) == 1U);
    assert(r.temp_q4 == 101 && r.cj_q16 == 320);

    assert(dy_max31855_decode(make_tc_raw((int16_t)(-10 * 4 - 2), (int16_t)(-5 * 16), 0U), &r) == 1U);
    assert(r.temp_q4 == -42 && r.cj_q16 == -80);

    assert(dy_max31855_decode(make_tc_raw(1000 * 4, 25 * 16, 0x01U), &r) == 0U);
    assert((r.fault_flags & DY_TC_FAULT_OC) != 0U);

    /* MAX31855 保留位 D17 / D3 置位或冷端超规格范围必须判为总线/帧异常 */
    assert(dy_max31855_decode(make_tc_raw(25 * 4, 25 * 16, 0U) | (1UL << 17), &r) == 0U);
    assert((r.fault_flags & DY_TC_FAULT_RSV) != 0U);
    assert(dy_max31855_decode(make_tc_raw(25 * 4, 25 * 16, 0U) | (1UL << 3), &r) == 0U);
    assert((r.fault_flags & DY_TC_FAULT_RSV) != 0U);
    assert(dy_max31855_decode(make_tc_raw(25 * 4, (int16_t)(126 * 16), 0U), &r) == 0U);
    assert((r.fault_flags & DY_TC_FAULT_RSV) != 0U);
}

static void test_overflow_bounds(void)
{
    dy_auto_cfg_t a = {
        81U, DY_SHAPE_BLOCK, 1000U, 1000U, 1000U, 300U, 1000U, 200U,
        DY_PROC_QUENCH_TEMPER, 55, 1U, 200, 120U, 0, 0U, 0, 0U, 0U, 0, 0U
    };
    dy_proc_params_t p;
    dy_auto_apply_defaults(&a, 0);
    dy_calc_auto_process(&a, 0, &p);
    assert(p.geom.d_mm == 1000U);
    assert(p.geom.k_x100 == 133U);
    assert(p.geom.weight_g == 1570000000UL);
    assert(p.quench_min == 3458U);
}

static void test_material_library_integrity(void)
{
    uint16_t run_first = 0U;
    uint8_t ci, mi, k, ptype;

    assert(DY_CAT_COUNT == 20U);
    assert(DY_MAT_COUNT == 160U);

    for (ci = 0U; ci < DY_CAT_COUNT; ci++) {
        assert(DY_CATS[ci].first_mat == run_first);
        assert(DY_CATS[ci].mat_count > 0U);
        assert(DY_CATS[ci].quench_hrc >= 45 && DY_CATS[ci].quench_hrc <= 70);
        for (k = 0U; k + 1U < DY_TEMPER_PTS; k++) {
            assert(DY_CATS[ci].curve[k] > DY_CATS[ci].curve[k + 1U]);
        }
        run_first = (uint16_t)(run_first + DY_CATS[ci].mat_count);
    }
    assert(run_first == DY_MAT_COUNT);

    for (mi = 0U; mi < DY_MAT_COUNT; mi++) {
        const dy_material_t *m = &DY_MATS[mi];
        int16_t curve[DY_TEMPER_PTS];
        uint8_t j;

        assert(m->cat_idx < DY_CAT_COUNT);
        assert(mi >= DY_CATS[m->cat_idx].first_mat &&
               mi < (uint8_t)(DY_CATS[m->cat_idx].first_mat + DY_CATS[m->cat_idx].mat_count));
        assert(m->quench_c >= 750 && m->quench_c <= 1000);
        assert(m->def_temper_c >= 150 && m->def_temper_c <= 650);
        assert(m->alpha_x10 == 12U || m->alpha_x10 == 15U || m->alpha_x10 == 20U);
        assert(m->name[0] != '\0' && m->medium[0] != '\0' && m->usage[0] != '\0');

        for (j = (uint8_t)(mi + 1U); j < DY_MAT_COUNT; j++) {
            assert(strcmp(m->name, DY_MATS[j].name) != 0);
        }

        dy_mat_get_curve(mi, curve);
        for (k = 0U; k < DY_TEMPER_PTS; k++) {
            assert(curve[k] >= 12 && curve[k] <= 70);
        }
        assert(dy_mat_quench_hrc(mi) >= 40 && dy_mat_quench_hrc(mi) <= 70);

        for (ptype = DY_PROC_QUENCH_ONLY; ptype <= DY_PROC_ANNEAL; ptype++) {
            dy_auto_cfg_t a = {
                mi, DY_SHAPE_BLOCK, 60U, 40U, 20U, 30U, 100U, 1U,
                ptype, 0, 1U, 0, 0U, 0, 0U, 0, 0U, 0U, 0, 0U
            };
            dy_proc_params_t p;
            dy_auto_apply_defaults(&a, 0);
            dy_calc_auto_process(&a, 0, &p);
            assert(p.quench_c <= 1000);
            assert(p.quench_min >= 15U);
            if (ptype == DY_PROC_QT) {
                assert(a.do_temper == 1U);
                assert(a.temper_c >= 500 && a.temper_c <= 650);
                assert(a.temper_min >= 90U);
            } else if (ptype == DY_PROC_QUENCH_TEMPER) {
                assert(a.do_temper == 1U);
                assert(a.temper_c >= 150 && a.temper_c <= 500);
                assert(a.temper_min >= 60U);
            } else if (ptype == DY_PROC_ANNEAL) {
                assert(a.do_temper == 0U);
                assert(p.do_temper == 0U);
                assert(p.quench_c >= 550 && p.quench_c <= 900);
                assert(p.quench_c <= m->quench_c);
                assert(p.quench_min >= 30U);
                assert(p.temper_c >= 150 && p.temper_c < p.quench_c);
                assert(dy_est_total_min(&p) > p.quench_min);
            } else {
                assert(a.do_temper == 0U);
            }
            if (ptype != DY_PROC_ANNEAL) {
                dy_auto_on_hrc_changed(&a, 0);
                assert(a.temper_c >= 150 && a.temper_c <= 650);
            }
        }
    }
}

static void test_ctrl_pid_alarms_nvm(void)
{
    uint32_t i;
    double temp_c = 25.0;

    memset(s_nvm_valid, 0, sizeof(s_nvm_valid));
    memset(&s_in, 0, sizeof(s_in));
    s_ms = 0UL;
    s_tc_raw[0] = make_tc_raw(25 * 4, 25 * 16, 0U);
    s_tc_raw[1] = make_tc_raw(25 * 4, 25 * 16, 0U);

    dy_ctrl_init();
    assert(g_dy.cfg.power_rec == 0U);
    assert(g_dy.cfg.over_c == 1030);
    assert(g_dy.cfg.buzz_vol == 80U);
    assert(g_dy.cfg.lcd_bright == 80U);
    assert(s_bright == 80U);

    g_dy.cfg.lcd_bright = 40U;
    dy_ctrl_apply_brightness();
    assert(s_bright == 40U);
    g_dy.cfg.lcd_bright = 80U;
    dy_ctrl_apply_brightness();

    g_dy.cfg.power_rec = 1U;
    g_dy.cfg.auto_cfg.mat_idx = 3U; /* 45钢: 840C */
    assert(dy_ctrl_start(DY_MODE_AUTO) == 1U);
    assert(g_dy.running == 1U);

    for (i = 0UL; i < 9000UL; i++) {
        double u = (double)g_dy.out_permille / 1000.0;
        temp_c += (0.8 * u - (0.8 / 1975.0) * (temp_c - 25.0));
        s_tc_raw[0] = make_tc_raw((int16_t)(temp_c * 4.0), 25 * 16, 0U);
        s_ms += 1000UL;
        dy_ctrl_sim_sample_tc();
        dy_ctrl_sim_step_1s();
        if (g_dy.wait_confirm) break;
    }
    assert(g_dy.wait_confirm == 1U);

    dy_ctrl_stop_abort();
    s_tc_raw[0] = make_tc_raw(25 * 4, 25 * 16, 0U);
    dy_ctrl_sim_sample_tc();
    assert(dy_ctrl_start(DY_MODE_MANUAL) == 1U);
    dy_ctrl_sim_step_1s();
    for (i = 0UL; i < 1001UL; i++) {
        dy_ctrl_isr_1ms();
    }
    assert(s_ssr == 0U && s_cont == 0U);

    s_ms += 10UL;
    dy_ctrl_poll();

    s_tc_raw[0] = make_tc_raw(1035 * 4, 25 * 16, 0U);
    s_seen_cnt = 0U;
    dy_ctrl_sim_sample_tc();
    dy_ctrl_sim_step_1s();
    assert(g_dy.alarm == DY_ALARM_E01);
    assert(s_buzz_freq == 3200U && s_buzz_vol == 80U);
    s_ms += 130UL;
    dy_ctrl_poll();
    assert(s_buzz_freq == 2400U); /* E01 siren alternates 3200 <-> 2400 Hz */
    g_dy.cfg.buzz_vol = 0U;
    dy_ctrl_preview_volume();
    assert(s_buzz_vol == 0U); /* Mute overrides active output */
    g_dy.cfg.buzz_vol = 80U;
    assert(dy_ctrl_ack_alarm() == 0U);
    s_tc_raw[0] = make_tc_raw(1015 * 4, 25 * 16, 0U);
    dy_ctrl_sim_sample_tc();
    assert(dy_ctrl_ack_alarm() == 1U);
    assert(g_dy.alarm == DY_ALARM_NONE);

    s_tc_raw[0] = make_tc_raw(25 * 4, 25 * 16, 0U);
    dy_ctrl_sim_sample_tc();
    assert(dy_ctrl_start(DY_MODE_MANUAL) == 1U);
    s_tc_raw[0] = 0xFFFFFFFFUL;
    dy_ctrl_sim_sample_tc();
    dy_ctrl_sim_sample_tc();
    assert(g_dy.tc1_fault == 0U);
    dy_ctrl_sim_sample_tc();
    assert(g_dy.tc1_fault == 1U);
    dy_ctrl_sim_step_1s();
    assert(g_dy.alarm == DY_ALARM_E02);
    s_tc_raw[0] = make_tc_raw(25 * 4, 25 * 16, 0U);
    dy_ctrl_sim_sample_tc();
    assert(dy_ctrl_ack_alarm() == 1U);

    g_dy.cfg.mon_tc = 1U;
    assert(dy_ctrl_start(DY_MODE_MANUAL) == 1U);
    s_tc_raw[1] = make_tc_raw(70 * 4, 25 * 16, 0U);
    for (i = 0UL; i < 20UL; i++) {
        dy_ctrl_sim_sample_tc();
    }
    dy_ctrl_sim_step_1s();
    assert(g_dy.alarm == DY_ALARM_E03);
    s_tc_raw[1] = make_tc_raw(25 * 4, 25 * 16, 0U);
    dy_ctrl_sim_sample_tc();
    assert(dy_ctrl_ack_alarm() == 1U);
    g_dy.cfg.mon_tc = 0U;

    g_dy.cfg.manual_cfg.quench_c = 850;
    assert(dy_ctrl_start(DY_MODE_MANUAL) == 1U);
    for (i = 0UL; i < 605UL; i++) {
        s_ms += 1000UL;
        dy_ctrl_sim_step_1s();
        if (g_dy.alarm == DY_ALARM_E04) break;
    }
    assert(g_dy.alarm == DY_ALARM_E04);
    assert(dy_ctrl_ack_alarm() == 1U);

    s_in.estop = 1U;
    for (i = 0UL; i < 6UL; i++) { s_ms += 10UL; dy_ctrl_poll(); }
    dy_ctrl_sim_step_1s();
    assert(g_dy.alarm == DY_ALARM_E05);
    assert(s_buzz_freq == 3000U); /* E05 distinct 3000 Hz long + 2200 Hz short */
    assert(dy_ctrl_ack_alarm() == 0U);
    s_in.estop = 0U;
    for (i = 0UL; i < 6UL; i++) { s_ms += 10UL; dy_ctrl_poll(); }
    assert(dy_ctrl_ack_alarm() == 1U);

    s_in.ovp = 1U;
    for (i = 0UL; i < 6UL; i++) { s_ms += 10UL; dy_ctrl_poll(); }
    dy_ctrl_sim_step_1s();
    assert(g_dy.alarm == DY_ALARM_E06);
    assert(s_buzz_freq == 3400U); /* E06 distinct 3400 Hz rapid alarm */
    s_in.ovp = 0U;
    for (i = 0UL; i < 6UL; i++) { s_ms += 10UL; dy_ctrl_poll(); }
    assert(dy_ctrl_ack_alarm() == 1U);

    g_dy.cfg.power_rec = 1U;
    dy_ctrl_save_settings_if_dirty();
    assert(dy_ctrl_start(DY_MODE_AUTO) == 1U);
    dy_ctrl_init();
    assert(g_dy.running == 1U);
    assert(g_dy.cfg.power_rec == 1U);
}

static void test_annealing_all_160(void)
{
    uint16_t mi;
    dy_step_t steps[DY_MAX_STEPS];
    dy_proc_params_t p;
    uint32_t i;
    double temp_c = 25.0;

    memset(s_nvm_valid, 0, sizeof(s_nvm_valid));
    memset(&s_in, 0, sizeof(s_in));
    s_ms = 0UL;
    s_tc_raw[0] = make_tc_raw(25 * 4, 25 * 16, 0U);
    s_tc_raw[1] = make_tc_raw(25 * 4, 25 * 16, 0U);
    dy_ctrl_init();

    for (mi = 0U; mi < DY_MAT_COUNT; mi++) {
        int16_t ac = dy_mat_anneal_c((uint8_t)mi);
        uint8_t at = dy_mat_anneal_type((uint8_t)mi);
        int16_t cc = dy_mat_anneal_cool_c((uint8_t)mi);
        assert(ac >= 550 && ac <= 900);
        assert(ac <= DY_MATS[mi].quench_c);
        assert(at <= DY_ANN_STRESS);
        assert(cc >= 150 && cc < ac);
    }

    /* HT250 (99) 550C 去应力退火即使厚度 60mm 也不应触发 600C 预热 */
    g_dy.cfg.auto_cfg.mat_idx   = 99U;
    g_dy.cfg.auto_cfg.shape     = DY_SHAPE_BLOCK;
    g_dy.cfg.auto_cfg.len_mm    = 120U;
    g_dy.cfg.auto_cfg.wid_mm    = 80U;
    g_dy.cfg.auto_cfg.hei_mm    = 60U;
    g_dy.cfg.auto_cfg.proc_type = DY_PROC_ANNEAL;
    dy_auto_apply_anneal_defaults(&g_dy.cfg.auto_cfg, 300, 15U);
    dy_ctrl_calc_auto(&g_dy.cfg.auto_cfg, &p, NULL);
    assert(p.preheat == 0U);
    assert(p.quench_c == 550);

    /* 45钢 (3) 退火全流程仿真（含控速缓冷），必须直接随炉冷至 done=1 且无出炉淬火等待 */
    g_dy.cfg.auto_cfg.mat_idx   = 3U;
    g_dy.cfg.auto_cfg.len_mm    = 60U;
    g_dy.cfg.auto_cfg.wid_mm    = 40U;
    g_dy.cfg.auto_cfg.hei_mm    = 20U;
    g_dy.cfg.auto_cfg.proc_type = DY_PROC_ANNEAL;
    g_dy.cfg.anneal_cool_c      = 500;
    g_dy.cfg.anneal_cool_rate   = 180U;
    dy_auto_apply_anneal_defaults(&g_dy.cfg.auto_cfg, g_dy.cfg.anneal_cool_c, g_dy.cfg.anneal_hold_x10);
    dy_ctrl_calc_auto(&g_dy.cfg.auto_cfg, &p, NULL);
    assert(dy_ctrl_build_steps(&p, steps) == 3U);
    assert(steps[0].type == DY_STEP_QUENCH_RAMP);
    assert(steps[1].type == DY_STEP_QUENCH_HOLD);
    assert(steps[2].type == DY_STEP_COOL);

    assert(dy_ctrl_start(DY_MODE_AUTO) == 1U);
    for (i = 0UL; i < 40000UL && !g_dy.done; i++) {
        double u = (double)g_dy.out_permille / 1000.0;
        temp_c += (0.8 * u - (0.8 / 1975.0) * (temp_c - 25.0));
        s_tc_raw[0] = make_tc_raw((int16_t)(temp_c * 4.0), 25 * 16, 0U);
        s_ms += 1000UL;
        dy_ctrl_sim_sample_tc();
        dy_ctrl_sim_step_1s();
        assert(g_dy.wait_confirm == 0U);
    }
    assert(g_dy.done == 1U);
    assert(temp_c <= 503.0);
    dy_ctrl_finish_done();

    /* 测试全部 6 种可选退火模式及等温退火 5 步全流程 */
    {
        uint8_t mode;
        for (mode = 0U; mode < DY_ANN_COUNT; mode++) {
            g_dy.cfg.auto_cfg.mat_idx   = 3U; /* 45钢 */
            g_dy.cfg.auto_cfg.len_mm    = 60U;
            g_dy.cfg.auto_cfg.wid_mm    = 40U;
            g_dy.cfg.auto_cfg.hei_mm    = 20U;
            g_dy.cfg.auto_cfg.proc_type = DY_PROC_ANNEAL;
            dy_auto_apply_anneal_mode(&g_dy.cfg.auto_cfg, mode, 500, 15U);
            dy_ctrl_calc_auto(&g_dy.cfg.auto_cfg, &p, NULL);
            assert(p.anneal_type == mode);
            assert(p.quench_c >= 550 && p.quench_c <= 900);
            assert(p.quench_min >= 30U);
            assert(p.temper_c >= 150 && p.temper_c < p.quench_c);
            if (mode == DY_ANN_ISO) {
                assert(dy_ctrl_build_steps(&p, steps) == 5U);
                assert(steps[0].type == DY_STEP_QUENCH_RAMP);
                assert(steps[1].type == DY_STEP_QUENCH_HOLD);
                assert(steps[2].type == DY_STEP_COOL);
                assert(steps[3].type == DY_STEP_TEMPER_HOLD);
                assert(steps[4].type == DY_STEP_COOL);
                assert(p.iso_c >= 400 && p.iso_c < p.quench_c);
                assert(p.iso_min >= 60U);
            } else {
                assert(dy_ctrl_build_steps(&p, steps) == 3U);
            }
        }

        /* 实际跑完一遍 45钢 等温退火 */
        temp_c = 25.0;
        s_tc_raw[0] = make_tc_raw(25 * 4, 25 * 16, 0U);
        g_dy.cfg.auto_cfg.mat_idx   = 3U;
        g_dy.cfg.auto_cfg.proc_type = DY_PROC_ANNEAL;
        g_dy.cfg.anneal_cool_rate   = 0U;
        dy_auto_apply_anneal_mode(&g_dy.cfg.auto_cfg, DY_ANN_ISO, 500, 15U);
        dy_ctrl_sim_sample_tc();
        assert(dy_ctrl_start(DY_MODE_AUTO) == 1U);
        for (i = 0UL; i < 40000UL && !g_dy.done; i++) {
            double u = (double)g_dy.out_permille / 1000.0;
            temp_c += (0.8 * u - (0.8 / 1975.0) * (temp_c - 25.0));
            s_tc_raw[0] = make_tc_raw((int16_t)(temp_c * 4.0), 25 * 16, 0U);
            s_ms += 1000UL;
            dy_ctrl_sim_sample_tc();
            dy_ctrl_sim_step_1s();
            assert(g_dy.wait_confirm == 0U);
        }
        assert(g_dy.done == 1U);
        assert(g_dy.has_last_run == 1U && g_dy.batch_no >= 1U);
        {
            uint16_t prev_b = g_dy.batch_no;
            /* 验证完成后不退回主菜单，直接再次启动批次 */
            assert(dy_ctrl_start((dy_run_mode_t)g_dy.mode) == 1U);
            assert(g_dy.done == 0U && g_dy.running == 1U && g_dy.step_idx == 0U);
            assert(g_dy.batch_no == (uint16_t)(prev_b + 1U));
        }
        dy_ctrl_stop_abort();
    }
}

static void test_cyclic_hardness_learning(void)
{
    dy_learn_stats_t st;
    dy_learn_sample_t rec[15];
    uint8_t k;
    int16_t est = 0, hmin = 0, hmax = 0;

    memset(s_nvm_valid, 0, sizeof(s_nvm_valid));
    s_ms = 0UL;
    dy_ctrl_init();
    assert(dy_learn_clear_all() == 1U);

    /* 未学习的 45钢 */
    dy_learn_eval(3U, 20U, 12U, &st);
    assert(st.sample_cnt == 0U && st.corr_hrc == 0 && st.spread_hrc == 3U);

    /* 录入 16 次样本测试环形覆盖：前 4 条 D=60 err=-4，后 12 条 D=20 err=-2 */
    for (k = 0U; k < 4U; k++) {
        assert(dy_learn_record(3U, 60U, 52U, 56) == 1U);
    }
    for (k = 0U; k < 12U; k++) {
        assert(dy_learn_record(3U, 20U, 54U, 56) == 1U);
    }

    /* 窗口 12 次只保留最近 12 条 (全是 -2) */
    dy_learn_eval(3U, 20U, 12U, &st);
    assert(st.sample_cnt == 12U && st.total_cnt == 15U);
    assert(st.avg_err_x10 == -20 && st.corr_hrc == -2 && st.spread_hrc == 1U);

    /* 窗口 15 次包含 3 条 D=60(-4) + 12 条 D=20(-2)，验证第 16 条已把最早的第 1 条挤出 */
    dy_learn_eval(3U, 20U, 15U, &st);
    assert(st.sample_cnt == 15U);
    /* D=20 加权：12*2*(-2) + 3*1*(-4) = -60, sum_w = 27 -> -2.2 (-22) */
    assert(st.avg_err_x10 == -22);

    /* 验证 D=60 查询时权重向 D=60(-4) 偏移，绝对值应更大（更负） */
    {
        dy_learn_stats_t st60;
        dy_learn_eval(3U, 60U, 15U, &st60);
        assert(st60.avg_err_x10 < st.avg_err_x10);
    }

    /* 断电重启恢复测试：dy_ctrl_init 重读 Flash 必须完全保留 */
    dy_ctrl_init();
    dy_learn_eval(3U, 20U, 12U, &st);
    assert(st.sample_cnt == 12U && st.corr_hrc == -2);

    /* 验证主界面预计硬度区间函数生效 */
    g_dy.cfg.auto_cfg.mat_idx   = 3U;
    g_dy.cfg.auto_cfg.len_mm    = 60U;
    g_dy.cfg.auto_cfg.wid_mm    = 40U;
    g_dy.cfg.auto_cfg.hei_mm    = 20U;
    g_dy.cfg.auto_cfg.proc_type = DY_PROC_QUENCH_ONLY;
    dy_ctrl_get_est_hrc_range(&g_dy.cfg.auto_cfg, &est, &hmin, &hmax, &st);
    assert(est == 54 && hmin == 53 && hmax == 55);

    /* 验证最近记录倒序读取 */
    assert(dy_learn_get_recent(3U, rec, 5U) == 5U);
    assert(rec[0].d_mm == 20U && rec[0].actual_hrc == 54U);

    /* 验证超过 31 种材料时 LRU 平滑淘汰不溢出 */
    for (k = 10U; k < 42U; k++) {
        assert(dy_learn_record(k, 25U, 55U, 54) == 1U);
    }
    assert(dy_learn_clear_mat(3U) == 1U);
    dy_learn_eval(3U, 20U, 12U, &st);
    assert(st.sample_cnt == 0U);
}

static void test_audit_regression_fixes(void)
{
    uint32_t i;
    double temp_c = 25.0;

    /* 1 & 2 & 6: 待机/自然炉冷/完工时主接触器必断开，自然炉冷无 PID 积分反扑，power_rec=0 零擦写快照页 */
    memset(s_nvm_valid, 0, sizeof(s_nvm_valid));
    memset(s_nvm_writes, 0, sizeof(s_nvm_writes));
    memset(&s_in, 0, sizeof(s_in));
    s_ms = 0UL;
    s_tc_raw[0] = make_tc_raw(25 * 4, 25 * 16, 0U);
    s_tc_raw[1] = make_tc_raw(25 * 4, 25 * 16, 0U);
    dy_ctrl_init();
    assert(s_cont == 0U);

    g_dy.cfg.power_rec = 0U;
    g_dy.cfg.auto_cfg.mat_idx   = 3U; /* 45钢 */
    g_dy.cfg.auto_cfg.shape     = DY_SHAPE_BLOCK;
    g_dy.cfg.auto_cfg.len_mm    = 60U;
    g_dy.cfg.auto_cfg.wid_mm    = 40U;
    g_dy.cfg.auto_cfg.hei_mm    = 20U;
    g_dy.cfg.auto_cfg.count     = 1U;
    g_dy.cfg.auto_cfg.proc_type = DY_PROC_QUENCH_TEMPER;
    dy_auto_apply_defaults(&g_dy.cfg.auto_cfg, 0);
    s_nvm_writes[DY_NVM_SLOT_SNAPSHOT] = 0UL;

    assert(dy_ctrl_start(DY_MODE_AUTO) == 1U);
    assert(s_cont == 1U);
    for (i = 0UL; i < 12000UL && !g_dy.wait_confirm; i++) {
        double u = (double)g_dy.out_permille / 1000.0;
        temp_c += (0.8 * u - (0.8 / 1975.0) * (temp_c - 25.0));
        s_tc_raw[0] = make_tc_raw((int16_t)(temp_c * 4.0), 25 * 16, 0U);
        s_ms += 1000UL;
        dy_ctrl_sim_sample_tc();
        dy_ctrl_sim_step_1s();
    }
    assert(g_dy.wait_confirm == 1U);
    dy_ctrl_confirm_wait();
    assert(g_dy.steps[g_dy.step_idx].type == DY_STEP_COOL);
    assert(s_cont == 0U && g_dy.out_permille == 0U);

    for (i = 0UL; i < 12000UL && !g_dy.wait_confirm; i++) {
        double u = (double)g_dy.out_permille / 1000.0;
        temp_c += (0.8 * u - (0.8 / 1975.0) * (temp_c - 25.0));
        s_tc_raw[0] = make_tc_raw((int16_t)(temp_c * 4.0), 25 * 16, 0U);
        s_ms += 1000UL;
        dy_ctrl_sim_sample_tc();
        dy_ctrl_sim_step_1s();
        if (g_dy.steps[g_dy.step_idx].type == DY_STEP_COOL) {
            assert(g_dy.out_permille == 0U && s_cont == 0U);
        }
    }
    assert(g_dy.wait_confirm == 1U);
    dy_ctrl_confirm_wait();
    assert(s_cont == 1U);
    for (i = 0UL; i < 12000UL && !g_dy.done; i++) {
        double u = (double)g_dy.out_permille / 1000.0;
        temp_c += (0.8 * u - (0.8 / 1975.0) * (temp_c - 25.0));
        s_tc_raw[0] = make_tc_raw((int16_t)(temp_c * 4.0), 25 * 16, 0U);
        s_ms += 1000UL;
        dy_ctrl_sim_sample_tc();
        dy_ctrl_sim_step_1s();
    }
    assert(g_dy.done == 1U && s_cont == 0U && g_dy.out_permille == 0U);
    dy_ctrl_finish_done();
    assert(s_cont == 0U);
    assert(s_nvm_writes[DY_NVM_SLOT_SNAPSHOT] == 0UL);

    /* 3: 断电恢复遇热电偶断线必须禁恢复；监视热电偶故障必须禁启动 */
    s_tc_raw[0] = make_tc_raw(25 * 4, 25 * 16, 0U);
    dy_ctrl_sim_sample_tc();
    g_dy.cfg.power_rec = 1U;
    dy_ctrl_save_settings_if_dirty();
    assert(dy_ctrl_start(DY_MODE_MANUAL) == 1U);
    s_tc_raw[0] = 0xFFFFFFFFUL;
    dy_ctrl_init();
    assert(g_dy.tc1_fault == 1U && g_dy.running == 0U && s_cont == 0U);

    s_tc_raw[0] = make_tc_raw(25 * 4, 25 * 16, 0U);
    s_tc_raw[1] = 0xFFFFFFFFUL;
    g_dy.cfg.power_rec = 0U;
    g_dy.cfg.mon_tc    = 1U;
    for (i = 0UL; i < 3UL; i++) {
        dy_ctrl_sim_sample_tc();
    }
    assert(g_dy.tc2_fault == 1U);
    assert(dy_ctrl_start(DY_MODE_MANUAL) == 0U);
    g_dy.cfg.mon_tc = 0U;
    s_tc_raw[1] = make_tc_raw(25 * 4, 25 * 16, 0U);
    dy_ctrl_sim_sample_tc();

    /* 4: PID 微分项 64 位防溢出（Kp=200, Td=600, 突变 +625C 时输出应维持 0 而不是溢出翻正） */
    g_dy.cfg.pid_kp_x10          = 200U;
    g_dy.cfg.pid_ti_s            = 0U;
    g_dy.cfg.pid_td_s            = 600U;
    g_dy.cfg.manual_cfg.quench_c = 100;
    s_tc_raw[0] = make_tc_raw(25 * 4, 25 * 16, 0U);
    dy_ctrl_sim_sample_tc();
    assert(dy_ctrl_start(DY_MODE_MANUAL) == 1U);
    s_tc_raw[0] = make_tc_raw(650 * 4, 25 * 16, 0U);
    dy_ctrl_sim_sample_tc();
    dy_ctrl_sim_step_1s();
    assert(g_dy.out_permille == 0U);
    dy_ctrl_stop_abort();

    /* 5: E04 在 60%~90% 中等输出欠温持续 10 分钟同样可报出 */
    g_dy.cfg.pid_kp_x10            = 35U;
    g_dy.cfg.pid_ti_s              = 0U;
    g_dy.cfg.pid_td_s              = 0U;
    g_dy.cfg.manual_cfg.quench_c   = 100;
    g_dy.cfg.manual_cfg.rate_c_min = 0U;
    s_tc_raw[0] = make_tc_raw(77 * 4, 25 * 16, 0U);
    dy_ctrl_sim_sample_tc();
    assert(dy_ctrl_start(DY_MODE_MANUAL) == 1U);
    dy_ctrl_sim_step_1s();
    assert(g_dy.out_permille > 600U && g_dy.out_permille < 900U);
    for (i = 0UL; i < 605UL && g_dy.alarm == DY_ALARM_NONE; i++) {
        s_ms += 1000UL;
        dy_ctrl_sim_step_1s();
    }
    assert(g_dy.alarm == DY_ALARM_E04);
    assert(dy_ctrl_ack_alarm() == 1U);

    /* 7: Flash 设置页越界参数加载钳位防护 */
    {
        dy_settings_t bad = g_dy.cfg;
        bad.over_c           = 2000;
        bad.pid_kp_x10       = 9999U;
        bad.learn_win        = 99U;
        bad.auto_cfg.mat_idx = 250U;
        bad.auto_cfg.proc_type = 9U;
        bad.crc16 = dy_crc16_ccitt((const uint8_t *)&bad,
                                   (uint32_t)((const uint8_t *)&bad.crc16 - (const uint8_t *)&bad));
        assert(dy_port_nvm_write(DY_NVM_SLOT_SETTINGS, &bad, sizeof(bad)) == 1U);
        s_tc_raw[0] = make_tc_raw(25 * 4, 25 * 16, 0U);
        dy_ctrl_init();
        assert(g_dy.cfg.over_c == 1050);
        assert(g_dy.cfg.pid_kp_x10 == 200U);
        assert(g_dy.cfg.learn_win == DY_LEARN_MAX_WIN);
        assert(g_dy.cfg.auto_cfg.mat_idx == 0U);
        assert(g_dy.cfg.auto_cfg.proc_type == DY_PROC_QUENCH_ONLY);
    }

    /* 8: 修改全局 hrc_corr 不应漂移已学习材料的修正值 */
    assert(dy_learn_clear_all() == 1U);
    assert(dy_learn_record(3U, 20U, 54U, 56) == 1U);
    g_dy.cfg.learn_en = 1U;
    g_dy.cfg.hrc_corr = 5;
    assert(dy_ctrl_eff_hrc_corr(3U, 20U) == -2);
    assert(dy_ctrl_eff_hrc_corr(0U, 20U) == 5);
}

static void test_audit_regression_fixes_v2(void)
{
    uint32_t i;

    /* V2-1: 急停(E05)/独立超温(E06) 5ms 消抖确认后立即锁存，杜绝 <250ms 瞬态脉冲漏锁 */
    memset(s_nvm_valid, 0, sizeof(s_nvm_valid));
    memset(s_nvm_writes, 0, sizeof(s_nvm_writes));
    memset(&s_in, 0, sizeof(s_in));
    s_ms = 0UL;
    s_tc_raw[0] = make_tc_raw(25 * 4, 25 * 16, 0U);
    s_tc_raw[1] = make_tc_raw(25 * 4, 25 * 16, 0U);
    dy_ctrl_init();
    assert(dy_ctrl_start(DY_MODE_MANUAL) == 1U);

    s_in.estop = 1U;
    /* 仅推进 30 ms (< 250 ms 热电偶周期)，绝不调用 dy_ctrl_sim_step_1s() */
    for (i = 0UL; i < 6UL; i++) { s_ms += 5UL; dy_ctrl_poll(); }
    assert(g_dy.alarm == DY_ALARM_E05 && s_cont == 0U && s_ssr == 0U);
    s_in.estop = 0U;
    for (i = 0UL; i < 6UL; i++) { s_ms += 5UL; dy_ctrl_poll(); }
    assert(dy_ctrl_ack_alarm() == 1U);

    /* V2-2: 正常停机零电流分断时序（先拉低 SSR，延时 30 ms 过零灭弧后再断开主接触器） */
    assert(dy_ctrl_start(DY_MODE_MANUAL) == 1U);
    /* 等待 100 ms 接触器防拉弧吸合延时 */
    for (i = 0UL; i < 110UL; i++) { s_ms += 1UL; dy_ctrl_isr_1ms(); dy_ctrl_poll(); }
    dy_ctrl_sim_step_1s();
    for (i = 0UL; i < 5UL; i++) { s_ms += 1UL; dy_ctrl_isr_1ms(); }
    assert(s_cont == 1U && s_ssr == 1U);

    dy_ctrl_set_pause(1U);
    assert(s_ssr == 0U && s_cont == 1U); /* 立即关 SSR，但接触器等待 30 ms 灭弧 */
    for (i = 0UL; i < 29UL; i++) { s_ms += 1UL; dy_ctrl_isr_1ms(); }
    assert(s_ssr == 0U && s_cont == 1U);
    s_ms += 1UL;
    dy_ctrl_isr_1ms();
    assert(s_ssr == 0U && s_cont == 0U); /* 满 30 ms 后自动释放接触器 */

    /* V2-3: 主循环卡死强断后恢复必须重新走满 100 ms 接触器先吸合延时，禁止带载吸合 */
    dy_ctrl_set_pause(0U);
    for (i = 0UL; i < 110UL; i++) { s_ms += 1UL; dy_ctrl_isr_1ms(); dy_ctrl_poll(); }
    dy_ctrl_sim_step_1s();
    for (i = 0UL; i < 5UL; i++) { s_ms += 1UL; dy_ctrl_isr_1ms(); }
    assert(s_cont == 1U && s_ssr == 1U);
    for (i = 0UL; i < 1005UL; i++) { s_ms += 1UL; dy_ctrl_isr_1ms(); }
    assert(s_cont == 0U && s_ssr == 0U);
    /* 恢复主循环：立即吸合接触器，但在 100 ms 内 SSR 必须维持 0 */
    s_ms += 1UL;
    dy_ctrl_poll();
    assert(s_cont == 1U);
    for (i = 0UL; i < 50UL; i++) {
        s_ms += 1UL;
        dy_ctrl_isr_1ms();
        dy_ctrl_poll();
        assert(s_ssr == 0U);
    }
    for (i = 0UL; i < 60UL; i++) {
        s_ms += 1UL;
        dy_ctrl_isr_1ms();
        dy_ctrl_poll();
    }
    assert(s_cont == 1U && s_ssr == 1U);
    dy_ctrl_stop_abort();
    for (i = 0UL; i < 35UL; i++) { s_ms += 1UL; dy_ctrl_isr_1ms(); }
    assert(s_cont == 0U && s_ssr == 0U);

    /* V2-4: 待机态 TC1 断线 + TC2 测到超温时仍须触发 E01；开机双偶偏差须阻止断电恢复 */
    g_dy.cfg.mon_tc = 1U;
    g_dy.cfg.over_c = 1030;
    s_tc_raw[0] = 0xFFFFFFFFUL;
    s_tc_raw[1] = make_tc_raw(1040 * 4, 25 * 16, 0U);
    for (i = 0UL; i < 3UL; i++) { dy_ctrl_sim_sample_tc(); }
    dy_ctrl_sim_step_1s();
    assert(g_dy.alarm == DY_ALARM_E01);
    s_tc_raw[0] = make_tc_raw(25 * 4, 25 * 16, 0U);
    s_tc_raw[1] = make_tc_raw(25 * 4, 25 * 16, 0U);
    dy_ctrl_sim_sample_tc();
    assert(dy_ctrl_ack_alarm() == 1U);

    /* 并发报警测试：E04 复位时存在急停应立即切入 E05 且返回 0 */
    g_dy.cfg.mon_tc = 0U;
    g_dy.cfg.manual_cfg.quench_c = 850;
    assert(dy_ctrl_start(DY_MODE_MANUAL) == 1U);
    for (i = 0UL; i < 605UL && g_dy.alarm == DY_ALARM_NONE; i++) {
        s_ms += 1000UL;
        dy_ctrl_sim_step_1s();
    }
    assert(g_dy.alarm == DY_ALARM_E04);
    s_in.estop = 1U;
    for (i = 0UL; i < 6UL; i++) { s_ms += 5UL; dy_ctrl_poll(); }
    assert(dy_ctrl_ack_alarm() == 0U && g_dy.alarm == DY_ALARM_E05);
    s_in.estop = 0U;
    for (i = 0UL; i < 6UL; i++) { s_ms += 5UL; dy_ctrl_poll(); }
    assert(dy_ctrl_ack_alarm() == 1U);

    /* V2-5: 断电恢复保留 hold_elapsed_s 且开机双偶偏差 >30C 禁止恢复 */
    g_dy.cfg.power_rec = 1U;
    g_dy.cfg.mon_tc    = 1U;
    g_dy.cfg.manual_cfg.preheat    = 0U;
    g_dy.cfg.manual_cfg.quench_c   = 800;
    g_dy.cfg.manual_cfg.quench_min = 30U;
    g_dy.cfg.manual_cfg.do_temper  = 0U;
    dy_ctrl_save_settings_if_dirty();
    s_tc_raw[0] = make_tc_raw(800 * 4, 25 * 16, 0U);
    s_tc_raw[1] = make_tc_raw(800 * 4, 25 * 16, 0U);
    dy_ctrl_sim_sample_tc();
    assert(dy_ctrl_start(DY_MODE_MANUAL) == 1U);
    dy_ctrl_sim_step_1s(); /* ramp -> hold */
    for (i = 0UL; i < 120UL; i++) { s_ms += 1000UL; dy_ctrl_sim_step_1s(); }
    assert(g_dy.hold_elapsed_s == 120UL);
    dy_ctrl_set_pause(1U); /* 暂停写盘保存 hold_elapsed_s */
    dy_ctrl_init();        /* 模拟掉电重启：两路正常，应恢复并保留 120s 保温计时 */
    assert(g_dy.running == 1U && g_dy.hold_elapsed_s == 120UL);

    /* 再次模拟掉电重启但 TC2 偏差 +50C：即使仅采 3 次也必须拒绝自动恢复 */
    s_tc_raw[1] = make_tc_raw(850 * 4, 25 * 16, 0U);
    dy_ctrl_init();
    assert(g_dy.running == 0U && s_cont == 0U);

    /* V2-6: PID 超温 >50C 清零积分，不再出现积分冻结导致超温加热 */
    g_dy.cfg.mon_tc     = 0U;
    g_dy.cfg.power_rec  = 0U;
    g_dy.cfg.pid_kp_x10 = 5U; /* 0.5 %/C */
    g_dy.cfg.pid_ti_s   = 20U;
    g_dy.cfg.pid_td_s   = 0U;
    g_dy.cfg.manual_cfg.quench_c = 500;
    s_tc_raw[0] = make_tc_raw(490 * 4, 25 * 16, 0U);
    dy_ctrl_sim_sample_tc();
    assert(dy_ctrl_start(DY_MODE_MANUAL) == 1U);
    /* 在偏差 +10C 下运行 300 秒蓄满高积分 */
    for (i = 0UL; i < 300UL; i++) { dy_ctrl_sim_step_1s(); }
    assert(g_dy.out_permille > 500U);
    /* 突然超温 +60C (pv=560, err=-60C < -50C)：旧代码冻结积分会继续输出 >0，新代码必为 0 */
    s_tc_raw[0] = make_tc_raw(560 * 4, 25 * 16, 0U);
    dy_ctrl_sim_sample_tc();
    dy_ctrl_sim_step_1s();
    assert(g_dy.out_permille == 0U);
    dy_ctrl_stop_abort();

    /* V2-7: 等温退火温度不倒置（即使传入 anneal_c=350 也保证 anneal_c > iso_c > cool_c） */
    {
        dy_auto_cfg_t a = g_dy.cfg.auto_cfg;
        dy_proc_params_t p;
        a.proc_type     = DY_PROC_ANNEAL;
        a.anneal_mode   = DY_ANN_ISO;
        a.anneal_c      = 350;
        a.iso_c         = 650;
        a.anneal_cool_c = 500;
        dy_calc_auto_process_ex(&a, 0, 15U, 0U, &p);
        assert(p.quench_c >= 450);
        assert(p.iso_c <= p.quench_c - 50);
        assert(p.temper_c <= p.iso_c - 30);
    }
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "--dump") == 0) {
        dump_294_cases();
        return 0;
    }

    test_max31855();
    test_overflow_bounds();
    test_material_library_integrity();
    test_ctrl_pid_alarms_nvm();
    test_annealing_all_160();
    test_cyclic_hardness_learning();
    test_audit_regression_fixes();
    test_audit_regression_fixes_v2();

    printf("ALL UNIT TESTS PASSED (160 materials + anneal + cyclic learning + MAX31855 + 64-bit + PID + E01..E06 + NVM + audit v1/v2 fixes)\n");
    return 0;
}
