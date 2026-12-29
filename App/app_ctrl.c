/* ============================================================================
 * 模块名称：工艺状态机、整数 PID、SSR 调功、E01~E06 报警与掉电恢复（App/app_ctrl.c）
 * 模块职责：
 *   - 100% 脱离具体外设寄存器，所有硬件动作均通过 Drivers/bsp_port.h 抽象接口完成
 *   - 负责自动/手动淬火/回火/退火步骤生成、1 Hz PID 计算、5 ms 按键消抖与 1 ms SSR 斩波
 *   - 管理设置页(Slot 0) 与 断点快照(Slot 1) 的双字对齐 Flash 读写与 CRC16 校验
 * 修改指引：
 *   - 修改 PID 默认起点或退火默认设置：见 set_default_settings()
 *   - 修改工艺步骤流转顺序：见 dy_ctrl_build_steps() 与 dy_ctrl_sim_step_1s()
 * ============================================================================ */
#include "app_ctrl.h"
#include <string.h>

typedef char dy_chk_cfg_align[((sizeof(dy_settings_t) % 8U) == 0U &&
                               sizeof(dy_settings_t) <= 2048U) ? 1 : -1];
typedef char dy_chk_snap_align[((sizeof(dy_snapshot_t) % 8U) == 0U &&
                                sizeof(dy_snapshot_t) <= 2048U) ? 1 : -1];

dy_ctrl_state_t g_dy;

typedef enum {
    SND_NONE = 0,
    SND_ALARM_E01,
    SND_ALARM_E02,
    SND_ALARM_E03,
    SND_ALARM_E04,
    SND_ALARM_E05,
    SND_ALARM_E06,
    SND_WAIT,
    SND_DONE,
    SND_DOOR,
    SND_PREVIEW
} dy_sound_id_t;

typedef struct {
    uint16_t freq_hz;
    uint16_t dur_ms;
} dy_sound_step_t;

static const dy_sound_step_t SND_PAT_E01[2]  = { {3200U, 120U}, {2400U, 120U} };
static const dy_sound_step_t SND_PAT_E02[4]  = { {2700U, 100U}, {0U, 100U}, {2700U, 100U}, {0U, 900U} };
static const dy_sound_step_t SND_PAT_E03[6]  = { {2500U, 100U}, {0U, 100U}, {2500U, 100U}, {0U, 100U}, {2500U, 100U}, {0U, 700U} };
static const dy_sound_step_t SND_PAT_E04[2]  = { {2000U, 500U}, {0U, 500U} };
static const dy_sound_step_t SND_PAT_E05[4]  = { {3000U, 400U}, {0U, 100U}, {2200U, 150U}, {0U, 600U} };
static const dy_sound_step_t SND_PAT_E06[8]  = { {3400U, 80U}, {0U, 70U}, {3400U, 80U}, {0U, 70U}, {3400U, 80U}, {0U, 70U}, {3400U, 80U}, {0U, 400U} };
static const dy_sound_step_t SND_PAT_WAIT[3] = { {2400U, 150U}, {0U, 100U}, {2800U, 150U} };
static const dy_sound_step_t SND_PAT_DONE[3] = { {2000U, 140U}, {2500U, 140U}, {3200U, 280U} };
static const dy_sound_step_t SND_PAT_DOOR[1] = { {1800U, 150U} };
static const dy_sound_step_t SND_PAT_PREV[1] = { {2700U, 100U} };

/* Internal PID / filter / timer state */
typedef struct {
    dy_settings_t saved_cfg;
    uint32_t last_input_ms;
    uint32_t last_tc_ms;
    uint32_t last_pid_ms;
    uint32_t last_enc_ms;

    /* Debounce counters */
    uint8_t  raw_prev[6];
    uint8_t  db_state[6];
    uint8_t  db_cnt[6];

    /* Encoder long press */
    uint8_t  enc_pressed;
    uint32_t enc_down_ms;
    uint8_t  enc_long_fired;

    /* Thermocouple fault & deviation counters */
    uint8_t  tc1_err_cnt;
    uint8_t  tc2_err_cnt;
    uint16_t dev_ms;

    /* Ramp & PID */
    int32_t  ramp_acc;
    int32_t  i_acc;
    int32_t  prev_pv_q4;
    int32_t  dpv_filt_x16;
    uint8_t  pid_init;

    /* E04 Heater Failure monitor */
    uint16_t hf_sec;
    int16_t  hf_base_q4;

    /* Trend history timer */
    uint16_t hist_accum_s;

    /* Buzzer & yellow lamp blink */
    dy_sound_id_t snd_id;
    uint8_t       snd_step;
    uint32_t      snd_step_until_ms;
    uint16_t      remind_s;

    /* ISR SSR & stall monitor (volatile shared with 1 ms ISR) */
    volatile uint16_t isr_out_permille;
    volatile uint16_t isr_latched_permille;
    volatile uint16_t isr_win_ms;
    volatile uint16_t isr_stall_ms;
    volatile uint8_t  isr_armed;
    volatile uint8_t  isr_force_off;
    volatile uint8_t  isr_contactor_req;
    volatile uint8_t  isr_allow_heat;
    volatile uint8_t  isr_ssr_cooloff_ms;
    volatile uint8_t  cont_prev;
    uint8_t           snap_active;
    uint32_t          cont_on_ms;

    /* Event ring buffer */
    dy_event_t evt_q[16];
    uint8_t    evt_head;
    uint8_t    evt_tail;
} dy_ctrl_priv_t;

static dy_ctrl_priv_t s_priv;

uint16_t dy_crc16_ccitt(const uint8_t *data, uint32_t len)
{
    uint16_t crc = 0xFFFFU;
    uint32_t i;
    uint8_t b;

    for (i = 0UL; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (b = 0U; b < 8U; b++) {
            if ((crc & 0x8000U) != 0U) {
                crc = (uint16_t)((crc << 1) ^ 0x1021U);
            } else {
                crc = (uint16_t)(crc << 1);
            }
        }
    }
    return crc;
}

static uint16_t settings_crc(const dy_settings_t *s)
{
    return dy_crc16_ccitt((const uint8_t *)s,
                          (uint32_t)((const uint8_t *)&s->crc16 - (const uint8_t *)s));
}

static uint16_t snapshot_crc(const dy_snapshot_t *s)
{
    return dy_crc16_ccitt((const uint8_t *)s,
                          (uint32_t)((const uint8_t *)&s->crc16 - (const uint8_t *)s));
}

static void push_event(dy_evt_type_t type, int16_t delta, uint8_t accel)
{
    uint8_t next = (uint8_t)((s_priv.evt_head + 1U) & 0x0FU);
    if (next == s_priv.evt_tail) {
        return;
    }
    s_priv.evt_q[s_priv.evt_head].type  = type;
    s_priv.evt_q[s_priv.evt_head].delta = delta;
    s_priv.evt_q[s_priv.evt_head].accel = accel;
    s_priv.evt_head = next;
}

uint8_t dy_ctrl_pop_event(dy_event_t *evt)
{
    if (!evt || s_priv.evt_head == s_priv.evt_tail) {
        return 0U;
    }
    *evt = s_priv.evt_q[s_priv.evt_tail];
    s_priv.evt_tail = (uint8_t)((s_priv.evt_tail + 1U) & 0x0FU);
    return 1U;
}

static void get_sound_pattern(dy_sound_id_t id, const dy_sound_step_t **pat, uint8_t *cnt, uint8_t *loop)
{
    *loop = 0U;
    switch (id) {
    case SND_ALARM_E01: *pat = SND_PAT_E01;  *cnt = 2U; *loop = 1U; break;
    case SND_ALARM_E02: *pat = SND_PAT_E02;  *cnt = 4U; *loop = 1U; break;
    case SND_ALARM_E03: *pat = SND_PAT_E03;  *cnt = 6U; *loop = 1U; break;
    case SND_ALARM_E04: *pat = SND_PAT_E04;  *cnt = 2U; *loop = 1U; break;
    case SND_ALARM_E05: *pat = SND_PAT_E05;  *cnt = 4U; *loop = 1U; break;
    case SND_ALARM_E06: *pat = SND_PAT_E06;  *cnt = 8U; *loop = 1U; break;
    case SND_WAIT:      *pat = SND_PAT_WAIT; *cnt = 3U; break;
    case SND_DONE:      *pat = SND_PAT_DONE; *cnt = 3U; break;
    case SND_DOOR:      *pat = SND_PAT_DOOR; *cnt = 1U; break;
    case SND_PREVIEW:   *pat = SND_PAT_PREV; *cnt = 1U; break;
    default:            *pat = NULL;         *cnt = 0U; break;
    }
}

static void start_sound(dy_sound_id_t id)
{
    const dy_sound_step_t *pat = NULL;
    uint8_t cnt = 0U;
    uint8_t loop = 0U;
    uint32_t now = dy_port_millis();

    if (g_dy.cfg.buzz_vol == 0U || id == SND_NONE) {
        s_priv.snd_id = SND_NONE;
        dy_port_set_buzzer_tone(0U, 0U);
        return;
    }
    get_sound_pattern(id, &pat, &cnt, &loop);
    if (!pat || cnt == 0U) {
        s_priv.snd_id = SND_NONE;
        dy_port_set_buzzer_tone(0U, 0U);
        return;
    }
    s_priv.snd_id            = id;
    s_priv.snd_step          = 0U;
    s_priv.snd_step_until_ms = now + pat[0].dur_ms;
    dy_port_set_buzzer_tone(pat[0].freq_hz, (pat[0].freq_hz > 0U) ? g_dy.cfg.buzz_vol : 0U);
}

static void update_sound_engine(uint32_t now)
{
    const dy_sound_step_t *pat = NULL;
    uint8_t cnt = 0U;
    uint8_t loop = 0U;

    if (g_dy.cfg.buzz_vol == 0U) {
        if (s_priv.snd_id != SND_NONE) {
            s_priv.snd_id = SND_NONE;
            dy_port_set_buzzer_tone(0U, 0U);
        }
        return;
    }

    if (g_dy.alarm != DY_ALARM_NONE) {
        dy_sound_id_t want = (dy_sound_id_t)(SND_ALARM_E01 + (g_dy.alarm - DY_ALARM_E01));
        if (s_priv.snd_id != want) {
            start_sound(want);
            return;
        }
    } else if (s_priv.snd_id >= SND_ALARM_E01 && s_priv.snd_id <= SND_ALARM_E06) {
        s_priv.snd_id = SND_NONE;
        dy_port_set_buzzer_tone(0U, 0U);
        return;
    }

    if (s_priv.snd_id == SND_NONE) {
        return;
    }

    if ((int32_t)(now - s_priv.snd_step_until_ms) >= 0) {
        get_sound_pattern(s_priv.snd_id, &pat, &cnt, &loop);
        s_priv.snd_step++;
        if (s_priv.snd_step >= cnt) {
            if (loop) {
                s_priv.snd_step = 0U;
            } else {
                s_priv.snd_id = SND_NONE;
                dy_port_set_buzzer_tone(0U, 0U);
                return;
            }
        }
        s_priv.snd_step_until_ms = now + pat[s_priv.snd_step].dur_ms;
        dy_port_set_buzzer_tone(pat[s_priv.snd_step].freq_hz,
                                (pat[s_priv.snd_step].freq_hz > 0U) ? g_dy.cfg.buzz_vol : 0U);
    }
}

void dy_ctrl_apply_brightness(void)
{
    dy_port_lcd_set_brightness(g_dy.cfg.lcd_bright);
}

void dy_ctrl_preview_volume(void)
{
    if (g_dy.cfg.buzz_vol == 0U) {
        s_priv.snd_id = SND_NONE;
        dy_port_set_buzzer_tone(0U, 0U);
    } else {
        start_sound(SND_PREVIEW);
    }
}

void dy_ctrl_toast(const char *msg)
{
    if (!msg) {
        return;
    }
    strncpy(g_dy.toast_msg, msg, sizeof(g_dy.toast_msg) - 1U);
    g_dy.toast_msg[sizeof(g_dy.toast_msg) - 1U] = '\0';
    g_dy.toast_until_ms = dy_port_millis() + 2200UL;
    g_dy.toast_seq++;
}

static void set_default_settings(dy_settings_t *s)
{
    memset(s, 0, sizeof(*s));
    s->magic      = DY_SETTINGS_MAGIC;
    s->version    = DY_SETTINGS_VER;
    s->over_c     = 1030;
    s->cal_c      = 0;
    s->hrc_corr   = 0;
    s->band_c     = 5U;
    s->power_rec  = 0U; /* Conservative firmware default: 停止 */
    s->buzz_vol   = 80U;
    s->lcd_bright = 80U;
    s->mon_tc     = 0U; /* Second TC optional, off by default */
    s->pid_kp_x10       = 35U;
    s->pid_ti_s         = 400U;
    s->pid_td_s         = 80U;
    s->anneal_cool_c    = 500;
    s->anneal_cool_rate = 0U;
    s->anneal_hold_x10  = 15U;
    s->learn_en         = 1U;
    s->learn_win        = DY_LEARN_DEF_WIN;

    s->auto_cfg.mat_idx   = 0U;
    s->auto_cfg.shape     = DY_SHAPE_BLOCK;
    s->auto_cfg.len_mm    = 60U;
    s->auto_cfg.wid_mm    = 40U;
    s->auto_cfg.hei_mm    = 20U;
    s->auto_cfg.dia_mm    = 30U;
    s->auto_cfg.rnd_len   = 100U;
    s->auto_cfg.count     = 1U;
    s->auto_cfg.proc_type = DY_PROC_QUENCH_ONLY;
    dy_auto_apply_defaults(&s->auto_cfg, s->hrc_corr);
    dy_auto_apply_anneal_defaults(&s->auto_cfg, s->anneal_cool_c, s->anneal_hold_x10);

    s->manual_cfg.preheat     = 0U;
    s->manual_cfg.preheat_c   = 600;
    s->manual_cfg.preheat_min = 30U;
    s->manual_cfg.quench_c    = 850;
    s->manual_cfg.rate_c_min  = 0U;
    s->manual_cfg.quench_min  = 30U;
    s->manual_cfg.do_temper   = 0U;
    s->manual_cfg.temper_c    = 200;
    s->manual_cfg.temper_min  = 60U;

    s->crc16 = settings_crc(s);
}

static int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo) { return lo; }
    if (v > hi) { return hi; }
    return v;
}

static void sanitize_settings(dy_settings_t *s)
{
    dy_auto_cfg_t *a = &s->auto_cfg;
    dy_manual_cfg_t *m = &s->manual_cfg;

    s->over_c           = (int16_t)clamp_i32(s->over_c, 900, 1050);
    s->cal_c            = (int16_t)clamp_i32(s->cal_c, -50, 50);
    s->hrc_corr         = (int8_t)clamp_i32(s->hrc_corr, -10, 10);
    s->band_c           = (uint8_t)clamp_i32(s->band_c, 1, 20);
    s->power_rec        = s->power_rec ? 1U : 0U;
    s->buzz_vol         = (uint8_t)clamp_i32(s->buzz_vol, 0, 100);
    s->lcd_bright       = (uint8_t)clamp_i32(s->lcd_bright, 10, 100);
    s->mon_tc           = s->mon_tc ? 1U : 0U;
    s->pid_kp_x10       = (uint16_t)clamp_i32(s->pid_kp_x10, 1, 200);
    s->pid_ti_s         = (uint16_t)clamp_i32(s->pid_ti_s, 0, 3600);
    s->pid_td_s         = (uint16_t)clamp_i32(s->pid_td_s, 0, 600);
    s->anneal_cool_c    = (int16_t)clamp_i32(s->anneal_cool_c, 150, 600);
    s->anneal_cool_rate = (uint16_t)clamp_i32(s->anneal_cool_rate, 0, 300);
    s->anneal_hold_x10  = (uint8_t)clamp_i32(s->anneal_hold_x10, 10, 25);
    s->learn_en         = s->learn_en ? 1U : 0U;
    s->learn_win        = (uint8_t)clamp_i32(s->learn_win, DY_LEARN_MIN_WIN, DY_LEARN_MAX_WIN);

    if (a->mat_idx >= DY_MAT_COUNT) {
        a->mat_idx = 0U;
    }
    a->shape         = (a->shape <= DY_SHAPE_ROUND) ? a->shape : DY_SHAPE_BLOCK;
    a->len_mm        = (uint16_t)clamp_i32(a->len_mm, 5, 1000);
    a->wid_mm        = (uint16_t)clamp_i32(a->wid_mm, 5, 1000);
    a->hei_mm        = (uint16_t)clamp_i32(a->hei_mm, 5, 1000);
    a->dia_mm        = (uint16_t)clamp_i32(a->dia_mm, 5, 300);
    a->rnd_len       = (uint16_t)clamp_i32(a->rnd_len, 5, 1000);
    a->count         = (uint16_t)clamp_i32(a->count, 1, 200);
    a->proc_type     = (a->proc_type <= DY_PROC_ANNEAL) ? a->proc_type : DY_PROC_QUENCH_ONLY;
    a->target_hrc    = (int16_t)clamp_i32(a->target_hrc, 12, 70);
    a->do_temper     = a->do_temper ? 1U : 0U;
    a->temper_c      = (int16_t)clamp_i32(a->temper_c, 150, 650);
    a->temper_min    = (uint16_t)clamp_i32(a->temper_min, 10, 600);
    a->anneal_c      = (int16_t)clamp_i32(a->anneal_c, 300, 950);
    a->anneal_min    = (uint16_t)clamp_i32(a->anneal_min, 15, 600);
    a->anneal_cool_c = (int16_t)clamp_i32(a->anneal_cool_c, 150, 650);
    a->anneal_mode   = (a->anneal_mode < DY_ANN_COUNT) ? a->anneal_mode : DY_ANN_FULL;
    a->iso_c         = (int16_t)clamp_i32(a->iso_c, 400, 750);
    a->iso_min       = (uint16_t)clamp_i32(a->iso_min, 15, 600);
    if (a->anneal_mode == DY_ANN_ISO) {
        if (a->anneal_c < 450) { a->anneal_c = 450; }
        if (a->iso_c > (int16_t)(a->anneal_c - 50)) { a->iso_c = (int16_t)(a->anneal_c - 50); }
        if (a->anneal_cool_c > (int16_t)(a->iso_c - 30)) { a->anneal_cool_c = (int16_t)(a->iso_c - 30); }
    } else if (a->anneal_cool_c > (int16_t)(a->anneal_c - 50)) {
        a->anneal_cool_c = (a->anneal_c > 200) ? (int16_t)(a->anneal_c - 50) : 150;
    }

    m->preheat     = m->preheat ? 1U : 0U;
    m->preheat_c   = (int16_t)clamp_i32(m->preheat_c, 100, 800);
    m->preheat_min = (uint16_t)clamp_i32(m->preheat_min, 0, 600);
    m->quench_c    = (int16_t)clamp_i32(m->quench_c, 100, 1000);
    if (m->preheat && m->preheat_c > m->quench_c) { m->preheat_c = m->quench_c; }
    m->rate_c_min  = (uint16_t)clamp_i32(m->rate_c_min, 0, 50);
    m->quench_min  = (uint16_t)clamp_i32(m->quench_min, 1, 600);
    m->do_temper   = m->do_temper ? 1U : 0U;
    m->temper_c    = (int16_t)clamp_i32(m->temper_c, 100, 700);
    if (m->do_temper && m->temper_c > m->quench_c) { m->temper_c = m->quench_c; }
    m->temper_min  = (uint16_t)clamp_i32(m->temper_min, 1, 600);
}

static void write_snapshot(uint8_t active)
{
    dy_snapshot_t snap;
    if (active == 0U && !s_priv.snap_active) {
        return;
    }
    memset(&snap, 0, sizeof(snap));
    snap.magic          = DY_SNAPSHOT_MAGIC;
    snap.active         = active;
    snap.mode           = g_dy.mode;
    snap.step_idx       = g_dy.step_idx;
    snap.elapsed_s      = g_dy.run_elapsed_s;
    snap.hold_elapsed_s = g_dy.hold_elapsed_s;
    snap.params         = g_dy.proc;
    snap.crc16          = snapshot_crc(&snap);
    if (dy_port_nvm_write(DY_NVM_SLOT_SNAPSHOT, &snap, sizeof(snap))) {
        s_priv.snap_active = active ? 1U : 0U;
    }
}

void dy_ctrl_factory_reset(void)
{
    set_default_settings(&g_dy.cfg);
    dy_ctrl_apply_brightness();
    dy_ctrl_save_settings_if_dirty();
    dy_ctrl_toast("已恢复出厂参数");
}

void dy_ctrl_save_settings_if_dirty(void)
{
    g_dy.cfg.magic   = DY_SETTINGS_MAGIC;
    g_dy.cfg.version = DY_SETTINGS_VER;
    g_dy.cfg.crc16   = settings_crc(&g_dy.cfg);

    if (memcmp(&g_dy.cfg, &s_priv.saved_cfg, sizeof(dy_settings_t)) != 0) {
        if (dy_port_nvm_write(DY_NVM_SLOT_SETTINGS, &g_dy.cfg, sizeof(dy_settings_t))) {
            s_priv.saved_cfg = g_dy.cfg;
        }
    }
}

uint8_t dy_ctrl_build_steps(const dy_proc_params_t *p, dy_step_t out_steps[DY_MAX_STEPS])
{
    uint8_t n = 0U;
    if (!p || !out_steps) {
        return 0U;
    }

    if (p->preheat) {
        out_steps[n].type       = DY_STEP_PREHEAT_RAMP;
        out_steps[n].target_c   = p->preheat_c;
        out_steps[n].hold_min   = 0U;
        out_steps[n].name       = "预热升温";
        out_steps[n].short_name = "预热";
        n++;

        out_steps[n].type       = DY_STEP_PREHEAT_HOLD;
        out_steps[n].target_c   = p->preheat_c;
        out_steps[n].hold_min   = p->preheat_min;
        out_steps[n].name       = "预热保温";
        out_steps[n].short_name = "预保";
        n++;
    }

    if (p->proc_type == DY_PROC_ANNEAL) {
        out_steps[n].type       = DY_STEP_QUENCH_RAMP;
        out_steps[n].target_c   = p->quench_c;
        out_steps[n].hold_min   = 0U;
        out_steps[n].name       = "退火升温";
        out_steps[n].short_name = "升温";
        n++;

        out_steps[n].type       = DY_STEP_QUENCH_HOLD;
        out_steps[n].target_c   = p->quench_c;
        out_steps[n].hold_min   = p->quench_min;
        out_steps[n].name       = "退火保温";
        out_steps[n].short_name = "保温";
        n++;

        if (p->anneal_type == DY_ANN_ISO && p->iso_min > 0U && n + 2U < DY_MAX_STEPS) {
            out_steps[n].type       = DY_STEP_COOL;
            out_steps[n].target_c   = p->iso_c;
            out_steps[n].hold_min   = 0U;
            out_steps[n].name       = "降至等温";
            out_steps[n].short_name = "等降";
            n++;

            out_steps[n].type       = DY_STEP_TEMPER_HOLD;
            out_steps[n].target_c   = p->iso_c;
            out_steps[n].hold_min   = p->iso_min;
            out_steps[n].name       = "等温保温";
            out_steps[n].short_name = "等温";
            n++;
        }

        out_steps[n].type       = DY_STEP_COOL;
        out_steps[n].target_c   = p->temper_c;
        out_steps[n].hold_min   = 0U;
        out_steps[n].name       = "随炉缓冷";
        out_steps[n].short_name = "缓冷";
        n++;
        return n;
    }

    out_steps[n].type       = DY_STEP_QUENCH_RAMP;
    out_steps[n].target_c   = p->quench_c;
    out_steps[n].hold_min   = 0U;
    out_steps[n].name       = "淬火升温";
    out_steps[n].short_name = "升温";
    n++;

    out_steps[n].type       = DY_STEP_QUENCH_HOLD;
    out_steps[n].target_c   = p->quench_c;
    out_steps[n].hold_min   = p->quench_min;
    out_steps[n].name       = "淬火保温";
    out_steps[n].short_name = "保温";
    n++;

    out_steps[n].type       = DY_STEP_WAIT_QUENCH;
    out_steps[n].target_c   = p->quench_c;
    out_steps[n].hold_min   = 0U;
    out_steps[n].name       = "出炉淬火";
    out_steps[n].short_name = "出炉";
    n++;

    if (p->do_temper) {
        out_steps[n].type       = DY_STEP_COOL;
        out_steps[n].target_c   = p->temper_c;
        out_steps[n].hold_min   = 0U;
        out_steps[n].name       = "炉冷降温";
        out_steps[n].short_name = "降温";
        n++;

        out_steps[n].type       = DY_STEP_WAIT_LOAD;
        out_steps[n].target_c   = p->temper_c;
        out_steps[n].hold_min   = 0U;
        out_steps[n].name       = "回火装炉";
        out_steps[n].short_name = "装炉";
        n++;

        out_steps[n].type       = DY_STEP_TEMPER_HOLD;
        out_steps[n].target_c   = p->temper_c;
        out_steps[n].hold_min   = p->temper_min;
        out_steps[n].name       = (p->proc_type == DY_PROC_QT) ? "调质回火" : "回火保温";
        out_steps[n].short_name = (p->proc_type == DY_PROC_QT) ? "调质" : "回火";
        n++;
    }

    return n;
}

static void reset_pid_state(void)
{
    s_priv.i_acc        = 0;
    s_priv.prev_pv_q4   = g_dy.pv_q4;
    s_priv.dpv_filt_x16 = 0;
    s_priv.ramp_acc     = 0;
    s_priv.pid_init     = 1U;
    s_priv.hf_sec       = 0U;
    s_priv.hf_base_q4   = g_dy.pv_q4;
}

static void apply_output(uint16_t permille)
{
    if (permille > 1000U) {
        permille = 1000U;
    }
    g_dy.out_permille       = permille;
    g_dy.power_w            = (uint16_t)(((uint32_t)permille * DY_HEATER_POWER_W + 500UL) / 1000UL);
    g_dy.curr_da            = (uint16_t)(((uint32_t)permille * DY_HEATER_CURR_DA + 500UL) / 1000UL);
    s_priv.isr_out_permille = permille;
    if (permille == 0U) {
        s_priv.isr_latched_permille = 0U;
    } else if (s_priv.isr_latched_permille == 0U) {
        s_priv.isr_win_ms           = 0U;
        s_priv.isr_latched_permille = permille;
    }
}

static uint8_t is_natural_cool_step(void)
{
    if (!g_dy.running || g_dy.step_idx >= g_dy.step_count) {
        return 0U;
    }
    if (g_dy.steps[g_dy.step_idx].type != DY_STEP_COOL) {
        return 0U;
    }
    if (g_dy.proc.proc_type == DY_PROC_ANNEAL &&
        (uint8_t)(g_dy.step_idx + 1U) == g_dy.step_count &&
        g_dy.proc.cool_rate_c_h > 0U) {
        return 0U;
    }
    return 1U;
}

static void update_contactor_and_lamps(void)
{
    uint32_t now = dy_port_millis();
    uint8_t green  = 0U;
    uint8_t yellow = 0U;
    uint8_t red    = 0U;
    uint8_t cont   = 0U;
    uint8_t emerg  = (uint8_t)((g_dy.alarm != DY_ALARM_NONE || g_dy.estop || g_dy.ovp ||
                                s_priv.isr_force_off) ? 1U : 0U);

    if (g_dy.alarm != DY_ALARM_NONE) {
        red = 1U;
    } else {
        /* 仅在运行、未暂停、未完工、安全链闭合且非自然炉冷阶段，才允许主接触器吸合 */
        cont = (uint8_t)((g_dy.running && !g_dy.paused && !g_dy.done &&
                          !g_dy.estop && !g_dy.ovp && !g_dy.door_open &&
                          !is_natural_cool_step()) ? 1U : 0U);
        if (g_dy.running) {
            if (g_dy.wait_confirm || g_dy.done || g_dy.paused || g_dy.door_open) {
                /* 1 Hz blink for Yellow tower lamp */
                yellow = (uint8_t)(((now / 500UL) & 1UL) == 0UL ? 1U : 0U);
            } else {
                green = 1U;
            }
        }
    }

    if (emerg) {
        /* 紧急情况（报警/急停/超温/主循环卡死）：立即同时切断 SSR 与主接触器 */
        s_priv.isr_allow_heat     = 0U;
        s_priv.isr_contactor_req  = 0U;
        s_priv.isr_ssr_cooloff_ms = 0U;
        s_priv.cont_prev          = 0U;
        dy_port_set_ssr(0U);
        dy_port_set_contactor(0U);
    } else if (cont) {
        if (!s_priv.cont_prev) {
            s_priv.cont_on_ms = now;
        }
        s_priv.cont_prev         = 1U;
        s_priv.isr_contactor_req = 1U;
        /* 接触器先吸合、延时 100 ms 后再允许 SSR 导通，避免触点带载闭合拉弧 */
        s_priv.isr_allow_heat    = (uint8_t)(((uint32_t)(now - s_priv.cont_on_ms) >= DY_CONT_SSR_DELAY_MS)
                                                 ? 1U : 0U);
        dy_port_set_contactor(1U);
    } else {
        /* 正常关断：先立即关断 SSR，待过零灭弧延时(30 ms)后再断开主接触器 */
        s_priv.isr_allow_heat    = 0U;
        s_priv.isr_contactor_req = 0U;
        dy_port_set_ssr(0U);
        if (s_priv.cont_prev && s_priv.isr_ssr_cooloff_ms > 0U) {
            dy_port_set_contactor(1U);
        } else {
            s_priv.cont_prev = 0U;
            dy_port_set_contactor(0U);
        }
    }
    dy_port_set_lamps(green, yellow, red);
    update_sound_engine(now);
}

static void latch_alarm(dy_alarm_code_t code)
{
    if (g_dy.alarm != DY_ALARM_NONE) {
        return;
    }
    g_dy.alarm               = code;
    g_dy.running             = 0U;
    g_dy.paused              = 0U;
    g_dy.wait_confirm        = 0U;
    g_dy.done                = 0U;
    s_priv.isr_allow_heat    = 0U;
    s_priv.isr_contactor_req = 0U;
    apply_output(0U);
    dy_port_set_ssr(0U);
    dy_port_set_contactor(0U);
    write_snapshot(0U);
    start_sound((dy_sound_id_t)(SND_ALARM_E01 + (code - DY_ALARM_E01)));
    update_contactor_and_lamps();
}

static void push_history_point(void)
{
    int16_t pv_c = dy_ctrl_pv_c();
    int16_t sp_c = dy_ctrl_sp_c();

    if (g_dy.hist_count >= DY_HIST_CAP) {
        uint16_t i;
        uint16_t w = 0U;
        for (i = 0U; i < g_dy.hist_count; i += 2U) {
            g_dy.hist_pv[w] = g_dy.hist_pv[i];
            g_dy.hist_sp[w] = g_dy.hist_sp[i];
            w++;
        }
        g_dy.hist_count = w;
        if (g_dy.hist_dt_s < 30000U) {
            g_dy.hist_dt_s = (uint16_t)(g_dy.hist_dt_s * 2U);
        }
    }
    g_dy.hist_pv[g_dy.hist_count] = pv_c;
    g_dy.hist_sp[g_dy.hist_count] = sp_c;
    g_dy.hist_count++;
}

static void advance_step(void)
{
    dy_step_type_t prev_type = (g_dy.step_idx < g_dy.step_count)
                                   ? g_dy.steps[g_dy.step_idx].type
                                   : DY_STEP_PREHEAT_RAMP;

    g_dy.step_idx++;
    g_dy.hold_elapsed_s = 0UL;
    g_dy.wait_confirm   = 0U;
    s_priv.remind_s     = 0U;
    s_priv.ramp_acc     = 0L;

    if (g_dy.step_idx >= g_dy.step_count) {
        g_dy.done                = 1U;
        s_priv.isr_allow_heat    = 0U;
        s_priv.isr_contactor_req = 0U;
        apply_output(0U);
        write_snapshot(0U);
        start_sound(SND_DONE);
    } else {
        if (is_natural_cool_step()) {
            /* 进入自然炉冷：清零高温段 PID 积分并立即断开功率输出，防止积分冻结造成升温反扑 */
            s_priv.i_acc             = 0L;
            s_priv.isr_allow_heat    = 0U;
            s_priv.isr_contactor_req = 0U;
            apply_output(0U);
        } else if (prev_type == DY_STEP_COOL) {
            reset_pid_state();
        }
        if (g_dy.cfg.power_rec) {
            write_snapshot(1U);
        }
    }
    update_contactor_and_lamps();
}

static void enter_run_common(dy_run_mode_t mode, const dy_proc_params_t *proc,
                             uint8_t step_idx, uint32_t elapsed_s, uint32_t hold_elapsed_s)
{
    g_dy.mode           = (uint8_t)mode;
    g_dy.has_last_run   = 1U;
    g_dy.last_run_mode  = (uint8_t)mode;
    g_dy.batch_no++;
    g_dy.proc           = *proc;
    g_dy.step_count     = dy_ctrl_build_steps(&g_dy.proc, g_dy.steps);
    g_dy.step_idx       = (step_idx < g_dy.step_count) ? step_idx : 0U;
    g_dy.running        = 1U;
    g_dy.paused         = 0U;
    g_dy.wait_confirm   = 0U;
    g_dy.done           = 0U;
    g_dy.run_elapsed_s  = elapsed_s;
    g_dy.hold_elapsed_s = hold_elapsed_s;
    g_dy.sp_q4          = g_dy.pv_q4;
    g_dy.hist_count     = 0U;
    g_dy.hist_dt_s      = 20U;
    s_priv.hist_accum_s = 0U;
    s_priv.remind_s     = 0U;

    push_history_point();
    reset_pid_state();
    if (g_dy.cfg.power_rec) {
        write_snapshot(1U);
    }
    update_contactor_and_lamps();
}

void dy_ctrl_init(void)
{
    dy_settings_t loaded;
    dy_snapshot_t snap;
    dy_raw_inputs_t raw;

    memset(&g_dy, 0, sizeof(g_dy));
    memset(&s_priv, 0, sizeof(s_priv));

    set_default_settings(&g_dy.cfg);
    if (dy_port_nvm_read(DY_NVM_SLOT_SETTINGS, &loaded, sizeof(loaded))) {
        if (loaded.magic == DY_SETTINGS_MAGIC && loaded.version == DY_SETTINGS_VER &&
            loaded.crc16 == settings_crc(&loaded)) {
            g_dy.cfg = loaded;
        }
    }
    sanitize_settings(&g_dy.cfg);
    s_priv.saved_cfg = g_dy.cfg;
    dy_learn_init();
    dy_ctrl_apply_brightness();

    /* 开机间隔采样 3 次热电偶（间隔 100 ms 匹配 MAX31855 转换周期），确保断线/总线故障在启动与断电恢复前立即被判出 */
    dy_ctrl_sim_sample_tc();
    dy_port_wdg_feed();
    dy_port_delay_ms(100UL);
    dy_ctrl_sim_sample_tc();
    dy_port_wdg_feed();
    dy_port_delay_ms(100UL);
    dy_ctrl_sim_sample_tc();
    dy_port_wdg_feed();
    dy_port_read_inputs(&raw);
    g_dy.door_open = raw.door_open;
    g_dy.estop     = raw.estop;
    g_dy.ovp       = raw.ovp;
    s_priv.db_state[0] = s_priv.raw_prev[0] = raw.enc_sw;
    s_priv.db_state[1] = s_priv.raw_prev[1] = raw.btn_start;
    s_priv.db_state[2] = s_priv.raw_prev[2] = raw.btn_stop;
    s_priv.db_state[3] = s_priv.raw_prev[3] = raw.door_open;
    s_priv.db_state[4] = s_priv.raw_prev[4] = raw.estop;
    s_priv.db_state[5] = s_priv.raw_prev[5] = raw.ovp;

    /* 断电恢复检查（先校验快照全部字段合法性与传感器安全，再决定是否恢复或清零旧快照） */
    if (dy_port_nvm_read(DY_NVM_SLOT_SNAPSHOT, &snap, sizeof(snap)) &&
        snap.magic == DY_SNAPSHOT_MAGIC && snap.active == 1U &&
        snap.crc16 == snapshot_crc(&snap)) {
        dy_step_t tmp_steps[DY_MAX_STEPS];
        uint8_t n_steps;
        uint8_t resumed = 0U;
        uint8_t boot_tc_dev = 0U;
        uint8_t boot_over_t = 0U;
        int16_t max_safe_c  = (int16_t)(g_dy.cfg.over_c - 10);

        s_priv.snap_active = 1U;
        if (g_dy.cfg.mon_tc && !g_dy.tc1_fault && !g_dy.tc2_fault) {
            int32_t d = (int32_t)g_dy.tc1_q4 - (int32_t)g_dy.tc2_q4;
            if (d < 0L) { d = -d; }
            if (d > 30L * 4L) {
                boot_tc_dev = 1U;
            }
        }
        if ((!g_dy.tc1_fault && (g_dy.pv_q4 > (int16_t)(g_dy.cfg.over_c * 4) ||
                                 g_dy.tc1_q4 > (int16_t)(1060 * 4))) ||
            (g_dy.cfg.mon_tc && !g_dy.tc2_fault && g_dy.tc2_q4 > (int16_t)(g_dy.cfg.over_c * 4))) {
            boot_over_t = 1U;
        }
        if (g_dy.cfg.power_rec &&
            snap.mode <= DY_MODE_MANUAL &&
            snap.params.proc_type <= DY_PROC_ANNEAL &&
            snap.params.mat_idx < DY_MAT_COUNT &&
            snap.params.anneal_type < DY_ANN_COUNT &&
            snap.params.quench_c >= 100 && snap.params.quench_c <= max_safe_c &&
            (!snap.params.preheat || (snap.params.preheat_c >= 100 && snap.params.preheat_c <= max_safe_c)) &&
            snap.hold_elapsed_s <= 36000UL) {
            n_steps = dy_ctrl_build_steps(&snap.params, tmp_steps);
            if (n_steps > 0U && snap.step_idx < n_steps &&
                !g_dy.door_open && !g_dy.tc1_fault && s_priv.tc1_err_cnt == 0U &&
                !(g_dy.cfg.mon_tc && (g_dy.tc2_fault || g_dy.tc_dev_fault || boot_tc_dev)) &&
                !g_dy.estop && !g_dy.ovp && !boot_over_t) {
                enter_run_common((dy_run_mode_t)snap.mode, &snap.params,
                                 snap.step_idx, snap.elapsed_s, snap.hold_elapsed_s);
                dy_ctrl_toast("已从断电步骤恢复运行");
                resumed = 1U;
            }
        }
        if (!resumed) {
            /* 不满足恢复条件时立即作废旧快照，防止排除故障后再次上电时意外自动续烧旧工艺 */
            write_snapshot(0U);
            if (g_dy.cfg.power_rec) {
                dy_ctrl_toast("断电恢复条件不满足，已取消续跑");
            }
        }
    }

    update_contactor_and_lamps();
    s_priv.isr_armed = 1U;
}

uint8_t dy_ctrl_start(dy_run_mode_t mode)
{
    dy_proc_params_t p;

    if (g_dy.alarm != DY_ALARM_NONE) {
        dy_ctrl_toast("报警未复位，禁止启动");
        return 0U;
    }
    if (g_dy.estop) {
        dy_ctrl_toast("急停已动作，禁止启动");
        return 0U;
    }
    if (g_dy.ovp) {
        dy_ctrl_toast("独立超温动作，禁止启动");
        return 0U;
    }
    if (g_dy.door_open) {
        dy_ctrl_toast("炉门未关闭，禁止启动");
        return 0U;
    }
    if (g_dy.tc1_fault) {
        dy_ctrl_toast("热电偶故障，禁止启动");
        return 0U;
    }
    if (g_dy.cfg.mon_tc && (g_dy.tc2_fault || g_dy.tc_dev_fault)) {
        dy_ctrl_toast("监视热电偶异常，禁止启动");
        return 0U;
    }

    dy_ctrl_save_settings_if_dirty();

    if (mode == DY_MODE_MANUAL) {
        dy_calc_manual_process(&g_dy.cfg.manual_cfg, &p);
    } else {
        dy_ctrl_calc_auto(&g_dy.cfg.auto_cfg, &p, NULL);
    }
    {
        /* 工艺最高目标温度必须低于超温报警值 10C 以上，否则保温期必然误报 E01 */
        int16_t max_c = p.quench_c;
        if (p.preheat && p.preheat_c > max_c) {
            max_c = p.preheat_c;
        }
        if (max_c > (int16_t)(g_dy.cfg.over_c - 10)) {
            dy_ctrl_toast("目标温度接近超温报警值，禁止启动");
            return 0U;
        }
    }
    enter_run_common(mode, &p, 0U, 0UL, 0UL);
    return 1U;
}

int8_t dy_ctrl_eff_hrc_corr(uint8_t mat_idx, uint16_t d_mm)
{
    int32_t c = (int32_t)g_dy.cfg.hrc_corr;
    if (g_dy.cfg.learn_en) {
        dy_learn_stats_t st;
        dy_learn_eval(mat_idx, d_mm, g_dy.cfg.learn_win, &st);
        /* 已有学习样本的材料直接采用自学习偏差，避免与全局人工修正重复叠加 */
        if (st.sample_cnt > 0U) {
            c = (int32_t)st.corr_hrc;
        }
    }
    return (int8_t)clamp_i32(c, -20L, 20L);
}

void dy_ctrl_calc_auto(const dy_auto_cfg_t *a, dy_proc_params_t *out, dy_learn_stats_t *opt_stats)
{
    dy_geom_t g;
    dy_learn_stats_t st;
    int32_t eff_corr;

    if (!a || !out) {
        return;
    }
    dy_calc_geom(a, &g);
    dy_learn_eval(a->mat_idx, g.d_mm, g_dy.cfg.learn_win, &st);
    eff_corr = (g_dy.cfg.learn_en && st.sample_cnt > 0U)
                   ? (int32_t)st.corr_hrc
                   : (int32_t)g_dy.cfg.hrc_corr;
    eff_corr = clamp_i32(eff_corr, -20L, 20L);
    dy_calc_auto_process_ex(a, (int8_t)eff_corr,
                            g_dy.cfg.anneal_hold_x10, g_dy.cfg.anneal_cool_rate, out);
    if (opt_stats) {
        *opt_stats = st;
    }
}

void dy_ctrl_get_est_hrc_range(const dy_auto_cfg_t *a, int16_t *est_hrc,
                               int16_t *hrc_min, int16_t *hrc_max,
                               dy_learn_stats_t *opt_stats)
{
    dy_proc_params_t pr;
    dy_learn_stats_t st;
    int16_t est, spr, hmin, hmax;

    dy_ctrl_calc_auto(a, &pr, &st);
    est = pr.est_hrc;
    if (est < 12) {
        est = 12;
    } else if (est > 70) {
        est = 70;
    }
    spr = g_dy.cfg.learn_en ? (int16_t)st.spread_hrc : 3;
    hmin = (int16_t)(est - spr);
    hmax = (int16_t)(est + spr);
    if (hmin < 12) {
        hmin = 12;
    }
    if (hmax > 70) {
        hmax = 70;
    }
    if (est_hrc) { *est_hrc = est; }
    if (hrc_min) { *hrc_min = hmin; }
    if (hrc_max) { *hrc_max = hmax; }
    if (opt_stats) { *opt_stats = st; }
}

void dy_ctrl_stop_abort(void)
{
    g_dy.running             = 0U;
    g_dy.paused              = 0U;
    g_dy.wait_confirm        = 0U;
    g_dy.done                = 0U;
    s_priv.isr_allow_heat    = 0U;
    s_priv.isr_contactor_req = 0U;
    apply_output(0U);
    write_snapshot(0U);
    update_contactor_and_lamps();
}

void dy_ctrl_set_pause(uint8_t pause)
{
    if (!g_dy.running || g_dy.done) {
        return;
    }
    if (g_dy.paused && !pause) {
        reset_pid_state();
    }
    g_dy.paused = pause ? 1U : 0U;
    if (g_dy.paused) {
        s_priv.isr_allow_heat    = 0U;
        s_priv.isr_contactor_req = 0U;
        apply_output(0U);
        if (g_dy.cfg.power_rec) {
            write_snapshot(1U);
        }
    }
    update_contactor_and_lamps();
}

void dy_ctrl_confirm_wait(void)
{
    if (!g_dy.running || !g_dy.wait_confirm) {
        return;
    }
    advance_step();
    reset_pid_state();
    update_contactor_and_lamps();
}

void dy_ctrl_finish_done(void)
{
    dy_ctrl_stop_abort();
}

uint8_t dy_ctrl_alarm_still_active(void)
{
    switch (g_dy.alarm) {
    case DY_ALARM_E01: {
        int16_t rec_q4 = (int16_t)((g_dy.cfg.over_c - 10) * 4);
        uint8_t tc1_hot = (!g_dy.tc1_fault &&
                           (g_dy.pv_q4 > rec_q4 || g_dy.tc1_q4 > (int16_t)(1050 * 4))) ? 1U : 0U;
        uint8_t tc2_hot = (g_dy.cfg.mon_tc && !g_dy.tc2_fault && g_dy.tc2_q4 > rec_q4) ? 1U : 0U;
        uint8_t blind   = (g_dy.tc1_fault && !(g_dy.cfg.mon_tc && !g_dy.tc2_fault)) ? 1U : 0U;
        return (tc1_hot || tc2_hot || blind) ? 1U : 0U;
    }
    case DY_ALARM_E02:
        return g_dy.tc1_fault;
    case DY_ALARM_E03:
        return (g_dy.cfg.mon_tc && (g_dy.tc_dev_fault || g_dy.tc2_fault)) ? 1U : 0U;
    case DY_ALARM_E04:
        return 0U;
    case DY_ALARM_E05:
        return g_dy.estop;
    case DY_ALARM_E06:
        return g_dy.ovp;
    default:
        return 0U;
    }
}

static void check_alarms(void);

uint8_t dy_ctrl_ack_alarm(void)
{
    if (g_dy.alarm == DY_ALARM_NONE) {
        return 1U;
    }
    if (dy_ctrl_alarm_still_active()) {
        dy_ctrl_toast("故障未排除");
        return 0U;
    }
    g_dy.alarm = DY_ALARM_NONE;
    /* 立即复检是否存在其它并发故障（如 E04 复位时存在急停或超温） */
    check_alarms();
    update_contactor_and_lamps();
    return (g_dy.alarm == DY_ALARM_NONE) ? 1U : 0U;
}

void dy_ctrl_sim_sample_tc(void)
{
    uint32_t raw1 = 0UL;
    uint32_t raw2 = 0UL;
    dy_tc_reading_t r1;
    dy_tc_reading_t r2;

    if (dy_port_tc_read_raw(0U, &raw1) && dy_max31855_decode(raw1, &r1)) {
        g_dy.tc1_q4        = r1.temp_q4;
        g_dy.tc1_fault     = 0U;
        s_priv.tc1_err_cnt = 0U;
    } else {
        if (s_priv.tc1_err_cnt < 3U) {
            s_priv.tc1_err_cnt++;
        }
        if (s_priv.tc1_err_cnt >= 3U) {
            g_dy.tc1_fault = 1U;
        }
    }

    g_dy.pv_q4 = (int16_t)(g_dy.tc1_q4 + g_dy.cfg.cal_c * 4);

    if (g_dy.cfg.mon_tc) {
        if (dy_port_tc_read_raw(1U, &raw2) && dy_max31855_decode(raw2, &r2)) {
            g_dy.tc2_q4        = r2.temp_q4;
            g_dy.tc2_fault     = 0U;
            s_priv.tc2_err_cnt = 0U;
        } else {
            if (s_priv.tc2_err_cnt < 3U) {
                s_priv.tc2_err_cnt++;
            }
            if (s_priv.tc2_err_cnt >= 3U) {
                g_dy.tc2_fault = 1U;
            }
        }

        if (!g_dy.tc1_fault && !g_dy.tc2_fault) {
            int32_t diff = (int32_t)g_dy.tc1_q4 - (int32_t)g_dy.tc2_q4;
            if (diff < 0) {
                diff = -diff;
            }
            if (diff > 30 * 4) {
                if (s_priv.dev_ms < 5000U) {
                    s_priv.dev_ms += DY_TC_SAMPLE_MS;
                }
                if (s_priv.dev_ms >= 5000U) {
                    g_dy.tc_dev_fault = 1U;
                }
            } else {
                s_priv.dev_ms     = 0U;
                g_dy.tc_dev_fault = 0U;
            }
        } else {
            s_priv.dev_ms     = 0U;
            g_dy.tc_dev_fault = 0U;
        }
    } else {
        g_dy.tc2_fault    = 0U;
        g_dy.tc_dev_fault = 0U;
        s_priv.tc2_err_cnt = 0U;
        s_priv.dev_ms     = 0U;
    }
}

static void check_alarms(void)
{
    int16_t over_q4 = (int16_t)(g_dy.cfg.over_c * 4);
    uint8_t tc1_over = (!g_dy.tc1_fault &&
                        (g_dy.pv_q4 > over_q4 || g_dy.tc1_q4 > (int16_t)(1060 * 4))) ? 1U : 0U;
    uint8_t tc2_over = (g_dy.cfg.mon_tc && !g_dy.tc2_fault && g_dy.tc2_q4 > over_q4) ? 1U : 0U;

    if (g_dy.alarm != DY_ALARM_NONE) {
        return;
    }
    if (g_dy.estop) {
        latch_alarm(DY_ALARM_E05);
    } else if (g_dy.ovp) {
        latch_alarm(DY_ALARM_E06);
    } else if (tc1_over || tc2_over) {
        latch_alarm(DY_ALARM_E01);
    } else if (g_dy.tc1_fault && g_dy.running) {
        latch_alarm(DY_ALARM_E02);
    } else if (g_dy.cfg.mon_tc && (g_dy.tc_dev_fault || g_dy.tc2_fault) && g_dy.running) {
        latch_alarm(DY_ALARM_E03);
    }
}

static void run_pid_1s(void)
{
    int32_t err_q4;
    int32_t p_term;
    int32_t i_term = 0;
    int32_t d_term = 0;
    int32_t dpv_q4;
    int32_t out;
    int32_t max_i_acc;

    if (!s_priv.pid_init) {
        reset_pid_state();
    }

    err_q4 = (int32_t)g_dy.sp_q4 - (int32_t)g_dy.pv_q4;
    /* kp_x10 is 10*(%/C), err_q4 is 4*C -> (kp_x10 * err_q4) / 4 gives permille (0.1%) */
    p_term = ((int32_t)g_dy.cfg.pid_kp_x10 * err_q4) / 4;

    /* 对测量值 PV 微分并限幅+一阶低通，再用 64 位中间量防止高参数+温度跳变时 32 位溢出 */
    dpv_q4 = clamp_i32((int32_t)g_dy.pv_q4 - s_priv.prev_pv_q4, -200L, 200L);
    s_priv.prev_pv_q4 = g_dy.pv_q4;
    s_priv.dpv_filt_x16 = (s_priv.dpv_filt_x16 * 3L + dpv_q4 * 16L) / 4L;
    if (g_dy.cfg.pid_td_s > 0U) {
        int64_t num = -((int64_t)g_dy.cfg.pid_kp_x10 * (int64_t)g_dy.cfg.pid_td_s *
                        (int64_t)s_priv.dpv_filt_x16) / (4LL * 16LL);
        if (num < -1000LL) { num = -1000LL; }
        else if (num > 1000LL) { num = 1000LL; }
        d_term = (int32_t)num;
    }

    if (g_dy.cfg.pid_ti_s > 0U) {
        int32_t denom = 4L * (int32_t)g_dy.cfg.pid_ti_s;
        max_i_acc = 1000L * denom;
        /* 积分分离 + 抗饱和（Conditional Integration Anti-Windup）：
         * 1. 超温超 50℃ 时清零积分，避免高温段积分冻结造成超温继续加热；
         * 2. 在 ±50℃ 内且输出未同向饱和时才积分，抑制升温到位超调。 */
        if (err_q4 < -50L * 4L) {
            s_priv.i_acc = 0L;
        } else if (err_q4 <= 50L * 4L) {
            int32_t pre_out = p_term + (s_priv.i_acc / denom) + d_term;
            if (!((pre_out >= 1000L && err_q4 > 0L) || (pre_out <= 0L && err_q4 < 0L))) {
                s_priv.i_acc += (int32_t)g_dy.cfg.pid_kp_x10 * err_q4;
                if (s_priv.i_acc > max_i_acc) {
                    s_priv.i_acc = max_i_acc;
                } else if (s_priv.i_acc < 0L) {
                    s_priv.i_acc = 0L;
                }
            }
        }
        i_term = s_priv.i_acc / denom;
    } else {
        s_priv.i_acc = 0L;
    }

    out = p_term + i_term + d_term;
    if (out < 0) {
        out = 0;
    } else if (out > 1000) {
        out = 1000;
    }
    apply_output((uint16_t)out);
}

void dy_ctrl_sim_step_1s(void)
{
    uint8_t active_heat;
    int16_t band_q4 = (int16_t)(g_dy.cfg.band_c * 4U);
    int16_t diff_q4;

    check_alarms();

    active_heat = (uint8_t)(g_dy.running && !g_dy.paused && !g_dy.done &&
                            (g_dy.alarm == DY_ALARM_NONE) && !g_dy.door_open);

    if (active_heat) {
        const dy_step_t *st = &g_dy.steps[g_dy.step_idx];
        int16_t tgt_q4 = (int16_t)(st->target_c * 4);

        g_dy.run_elapsed_s++;

        switch (st->type) {
        case DY_STEP_PREHEAT_RAMP:
        case DY_STEP_QUENCH_RAMP:
            if (g_dy.proc.rate_c_min == 0U) {
                g_dy.sp_q4 = tgt_q4;
            } else {
                int32_t step_q4;
                s_priv.ramp_acc += (int32_t)g_dy.proc.rate_c_min * 4L;
                step_q4 = s_priv.ramp_acc / 60L;
                s_priv.ramp_acc %= 60L;
                if (g_dy.sp_q4 < tgt_q4) {
                    g_dy.sp_q4 = (int16_t)(g_dy.sp_q4 + step_q4);
                    if (g_dy.sp_q4 > tgt_q4) {
                        g_dy.sp_q4 = tgt_q4;
                    }
                } else if (g_dy.sp_q4 > tgt_q4) {
                    g_dy.sp_q4 = (int16_t)(g_dy.sp_q4 - step_q4);
                    if (g_dy.sp_q4 < tgt_q4) {
                        g_dy.sp_q4 = tgt_q4;
                    }
                }
            }
            diff_q4 = (int16_t)(g_dy.pv_q4 - tgt_q4);
            if (diff_q4 < 0) {
                diff_q4 = (int16_t)(-diff_q4);
            }
            if (g_dy.sp_q4 == tgt_q4 && diff_q4 <= band_q4) {
                advance_step();
            }
            break;

        case DY_STEP_PREHEAT_HOLD:
        case DY_STEP_QUENCH_HOLD:
        case DY_STEP_TEMPER_HOLD:
            g_dy.sp_q4 = tgt_q4;
            diff_q4 = (int16_t)(g_dy.pv_q4 - g_dy.sp_q4);
            if (diff_q4 < 0) {
                diff_q4 = (int16_t)(-diff_q4);
            }
            if (diff_q4 <= band_q4) {
                g_dy.hold_elapsed_s++;
                if (g_dy.cfg.power_rec && (g_dy.hold_elapsed_s % 900UL) == 0UL &&
                    g_dy.hold_elapsed_s < (uint32_t)st->hold_min * 60UL) {
                    write_snapshot(1U);
                }
            }
            if (g_dy.hold_elapsed_s >= (uint32_t)st->hold_min * 60UL) {
                advance_step();
            }
            break;

        case DY_STEP_COOL: {
            uint8_t is_final_cool = (uint8_t)((g_dy.step_idx + 1U) == g_dy.step_count);
            if (g_dy.proc.proc_type == DY_PROC_ANNEAL &&
                is_final_cool && g_dy.proc.cool_rate_c_h > 0U) {
                int32_t step_q4;
                s_priv.ramp_acc += (int32_t)g_dy.proc.cool_rate_c_h * 4L;
                step_q4 = s_priv.ramp_acc / 3600L;
                s_priv.ramp_acc %= 3600L;
                if (g_dy.sp_q4 > tgt_q4) {
                    g_dy.sp_q4 = (int16_t)(g_dy.sp_q4 - step_q4);
                    if (g_dy.sp_q4 < tgt_q4) {
                        g_dy.sp_q4 = tgt_q4;
                    }
                }
                if (g_dy.sp_q4 <= tgt_q4 && g_dy.pv_q4 <= (int16_t)(tgt_q4 + 2 * 4)) {
                    advance_step();
                }
            } else {
                g_dy.sp_q4 = tgt_q4;
                if (g_dy.pv_q4 <= (int16_t)(tgt_q4 + 2 * 4)) {
                    advance_step();
                }
            }
            break;
        }

        case DY_STEP_WAIT_QUENCH:
        case DY_STEP_WAIT_LOAD:
            g_dy.sp_q4 = tgt_q4;
            if (!g_dy.wait_confirm) {
                g_dy.wait_confirm = 1U;
                s_priv.remind_s   = 0U;
                start_sound(SND_WAIT);
            }
            break;

        default:
            break;
        }

        if (g_dy.running && !g_dy.done && (g_dy.alarm == DY_ALARM_NONE) &&
            !is_natural_cool_step()) {
            run_pid_1s();
        } else {
            apply_output(0U);
        }

        /* E04 加热异常检测（功率 > 60% 且欠温超 20C 时持续 10 分钟升温不足 2C） */
        if (g_dy.out_permille > 600U && (g_dy.sp_q4 - g_dy.pv_q4) > 20 * 4) {
            if (s_priv.hf_sec == 0U) {
                s_priv.hf_base_q4 = g_dy.pv_q4;
            }
            s_priv.hf_sec++;
            if (s_priv.hf_sec >= 600U) {
                int16_t rise_q4 = (int16_t)(g_dy.pv_q4 - s_priv.hf_base_q4);
                s_priv.hf_sec = 0U;
                s_priv.hf_base_q4 = g_dy.pv_q4;
                if (rise_q4 < 2 * 4) {
                    latch_alarm(DY_ALARM_E04);
                }
            }
        } else {
            s_priv.hf_sec     = 0U;
            s_priv.hf_base_q4 = g_dy.pv_q4;
        }

        /* Trend history recording */
        s_priv.hist_accum_s++;
        if (s_priv.hist_accum_s >= g_dy.hist_dt_s) {
            s_priv.hist_accum_s = 0U;
            push_history_point();
        }
    } else {
        apply_output(0U);
        s_priv.hf_sec = 0U;
    }

    /* 15-second reminder beep when waiting for operator, door open while running, or done */
    if (g_dy.running && (g_dy.wait_confirm || g_dy.done || g_dy.door_open)) {
        s_priv.remind_s++;
        if (s_priv.remind_s >= 15U) {
            s_priv.remind_s = 0U;
            if (g_dy.done) {
                start_sound(SND_DONE);
            } else if (g_dy.door_open) {
                start_sound(SND_DOOR);
            } else {
                start_sound(SND_WAIT);
            }
        }
    } else {
        s_priv.remind_s = 0U;
    }

    update_contactor_and_lamps();
}

static void poll_inputs_5ms(uint32_t now)
{
    dy_raw_inputs_t raw;
    uint8_t cur[6];
    uint8_t i;
    int16_t d;

    dy_port_read_inputs(&raw);
    cur[0] = raw.enc_sw;
    cur[1] = raw.btn_start;
    cur[2] = raw.btn_stop;
    cur[3] = raw.door_open;
    cur[4] = raw.estop;
    cur[5] = raw.ovp;

    for (i = 0U; i < 6U; i++) {
        if (cur[i] != s_priv.raw_prev[i]) {
            s_priv.raw_prev[i] = cur[i];
            s_priv.db_cnt[i]   = 0U;
        } else if (cur[i] != s_priv.db_state[i]) {
            s_priv.db_cnt[i]++;
            if (s_priv.db_cnt[i] >= (DY_DEBOUNCE_MS / DY_INPUT_POLL_MS)) {
                uint8_t prev_st = s_priv.db_state[i];
                s_priv.db_state[i] = cur[i];
                s_priv.db_cnt[i]   = 0U;

                if (i == 0U) {
                    if (cur[0] && !prev_st) {
                        s_priv.enc_pressed    = 1U;
                        s_priv.enc_down_ms    = now;
                        s_priv.enc_long_fired = 0U;
                    } else if (!cur[0] && prev_st) {
                        if (s_priv.enc_pressed && !s_priv.enc_long_fired) {
                            push_event(DY_EVT_ENC_CLICK, 0, 1U);
                        }
                        s_priv.enc_pressed = 0U;
                    }
                } else if (i == 1U && cur[1] && !prev_st) {
                    push_event(DY_EVT_START, 0, 1U);
                } else if (i == 2U && cur[2] && !prev_st) {
                    push_event(DY_EVT_STOP, 0, 1U);
                }
            }
        } else {
            s_priv.db_cnt[i] = 0U;
        }
    }

    if (s_priv.enc_pressed && !s_priv.enc_long_fired &&
        (uint32_t)(now - s_priv.enc_down_ms) >= DY_ENC_LONG_PRESS_MS) {
        s_priv.enc_long_fired = 1U;
        push_event(DY_EVT_ENC_LONG, 0, 1U);
    }

    if (g_dy.door_open != s_priv.db_state[3]) {
        g_dy.door_open = s_priv.db_state[3];
        if (g_dy.door_open && g_dy.running) {
            s_priv.isr_allow_heat    = 0U;
            s_priv.isr_contactor_req = 0U;
            apply_output(0U);
            if (!g_dy.done) {
                start_sound(SND_DOOR);
            }
        } else if (!g_dy.door_open && g_dy.running && !g_dy.paused) {
            reset_pid_state();
        }
    }
    g_dy.estop = s_priv.db_state[4];
    g_dy.ovp   = s_priv.db_state[5];
    if (g_dy.estop || g_dy.ovp) {
        /* 急停/独立超温每 5 ms 消抖确认后立即锁存，杜绝 250 ms 窗口内瞬态触发漏锁 */
        check_alarms();
    }

    d = dy_port_enc_get_delta();
    if (d != 0) {
        uint32_t dt = now - s_priv.last_enc_ms;
        uint8_t accel = 1U;
        if (s_priv.last_enc_ms != 0UL) {
            if (dt < 25UL) {
                accel = 10U;
            } else if (dt < 60UL) {
                accel = 5U;
            }
        }
        s_priv.last_enc_ms = now;
        push_event(DY_EVT_ENC_DELTA, d, accel);
    }
}

/* 长时间刷屏期间由绘图层逐行调用：维持主循环心跳、按 5 ms 节拍采样按键/安全输入并刷新接触器与声光，
 * 防止整屏重绘耗时过长时丢失短按键或误触发 1 秒主循环卡死保护（不处理 UI 事件，事件仍排队） */
void dy_ctrl_render_service(void)
{
    uint32_t now;

    if (!s_priv.isr_armed) {
        return;
    }
    s_priv.isr_stall_ms = 0U;
    now = dy_port_millis();
    if ((uint32_t)(now - s_priv.last_input_ms) >= DY_INPUT_POLL_MS) {
        s_priv.last_input_ms = now;
        poll_inputs_5ms(now);
        update_contactor_and_lamps();
    }
}

void dy_ctrl_poll(void)
{
    uint32_t now = dy_port_millis();

    /* Feed main-loop stall watchdog; if ISR previously forced off, force contactor 100 ms re-close delay */
    if (s_priv.isr_force_off) {
        s_priv.cont_prev          = 0U;
        s_priv.isr_allow_heat     = 0U;
        s_priv.isr_contactor_req  = 0U;
        s_priv.isr_ssr_cooloff_ms = 0U;
        s_priv.isr_stall_ms       = 0U;
        s_priv.isr_force_off      = 0U;
    } else {
        s_priv.isr_stall_ms = 0U;
    }

    if ((uint32_t)(now - s_priv.last_input_ms) >= DY_INPUT_POLL_MS) {
        s_priv.last_input_ms = now;
        poll_inputs_5ms(now);
    }

    if ((uint32_t)(now - s_priv.last_tc_ms) >= DY_TC_SAMPLE_MS) {
        s_priv.last_tc_ms = now;
        dy_ctrl_sim_sample_tc();
        check_alarms();
    }

    if ((uint32_t)(now - s_priv.last_pid_ms) >= DY_PID_PERIOD_MS) {
        s_priv.last_pid_ms += DY_PID_PERIOD_MS;
        if ((uint32_t)(now - s_priv.last_pid_ms) >= DY_PID_PERIOD_MS) {
            s_priv.last_pid_ms = now;
        }
        dy_ctrl_sim_step_1s();
    } else {
        update_contactor_and_lamps();
    }
}

void dy_ctrl_isr_1ms(void)
{
    uint16_t on_ms;

    if (!s_priv.isr_armed) {
        return;
    }

    if (s_priv.isr_stall_ms < 60000U) {
        s_priv.isr_stall_ms++;
    }
    if (s_priv.isr_stall_ms > DY_MAIN_STALL_MS) {
        s_priv.isr_force_off      = 1U;
        s_priv.isr_allow_heat     = 0U;
        s_priv.isr_contactor_req  = 0U;
        s_priv.isr_ssr_cooloff_ms = 0U;
        s_priv.cont_prev          = 0U;
        dy_port_set_ssr(0U);
        dy_port_set_contactor(0U);
        return;
    }

    if (s_priv.isr_win_ms == 0U) {
        s_priv.isr_latched_permille = s_priv.isr_out_permille;
    }

    if (!s_priv.isr_allow_heat || !s_priv.isr_contactor_req) {
        dy_port_set_ssr(0U);
        if (s_priv.isr_ssr_cooloff_ms > 0U) {
            s_priv.isr_ssr_cooloff_ms--;
            if (s_priv.isr_ssr_cooloff_ms == 0U && !s_priv.isr_contactor_req) {
                s_priv.cont_prev = 0U;
                dy_port_set_contactor(0U);
            }
        }
    } else {
        /* Quantize to 20 ms mains cycle slots inside 2000 ms window */
        uint8_t ssr_on;
        on_ms  = (uint16_t)((s_priv.isr_latched_permille / 10U) * DY_SSR_STEP_MS);
        ssr_on = (s_priv.isr_win_ms < on_ms) ? 1U : 0U;
        dy_port_set_ssr(ssr_on);
        if (ssr_on) {
            s_priv.isr_ssr_cooloff_ms = DY_SSR_OFF_CONT_DELAY_MS;
        } else if (s_priv.isr_ssr_cooloff_ms > 0U) {
            s_priv.isr_ssr_cooloff_ms--;
        }
    }

    s_priv.isr_win_ms++;
    if (s_priv.isr_win_ms >= DY_SSR_WINDOW_MS) {
        s_priv.isr_win_ms = 0U;
    }
}

int16_t dy_ctrl_pv_c(void)
{
    return (int16_t)((g_dy.pv_q4 + (g_dy.pv_q4 >= 0 ? 2 : -2)) / 4);
}

int16_t dy_ctrl_sp_c(void)
{
    return (int16_t)((g_dy.sp_q4 + (g_dy.sp_q4 >= 0 ? 2 : -2)) / 4);
}

uint8_t dy_ctrl_is_heating_active(void)
{
    return (uint8_t)(g_dy.running && !g_dy.paused && !g_dy.done &&
                     (g_dy.alarm == DY_ALARM_NONE) && !g_dy.door_open &&
                     (g_dy.out_permille > 20U));
}

const char *dy_ctrl_alarm_title(dy_alarm_code_t code)
{
    switch (code) {
    case DY_ALARM_E01: return "超温报警";
    case DY_ALARM_E02: return "热电偶断线";
    case DY_ALARM_E03: return "两路测温偏差过大";
    case DY_ALARM_E04: return "加热异常";
    case DY_ALARM_E05: return "急停";
    case DY_ALARM_E06: return "独立超温保护动作";
    default:           return "";
    }
}

const char *dy_ctrl_alarm_desc(dy_alarm_code_t code)
{
    switch (code) {
    case DY_ALARM_E01: return "炉温超过报警值，加热已切断";
    case DY_ALARM_E02: return "加热已切断，请检查热电偶及补偿导线";
    case DY_ALARM_E03: return "控温与监视热电偶相差超过30℃，请检查热电偶";
    case DY_ALARM_E04: return "功率很高但炉温不升，请检查加热丝、固态继电器、接触器";
    case DY_ALARM_E05: return "急停按钮已按下，主接触器已断开，松开后按停止复位";
    case DY_ALARM_E06: return "超温保护器已切断主回路，复位保护器后按停止复位";
    default:           return "";
    }
}
