/* ============================================================================
 * 模块名称：9 页面人机界面、菜单数据绑定与编码器交互（App/app_ui.c）
 * 模块职责：
 *   - 页面结构：主界面(含预计硬度范围/误差卡片)、自动模式(淬火/回火/调质/退火)、
 *     手动模式、参数设置、三级选材、运行监控(完成支持按●录入实测硬度)、硬度自学习页
 *   - 与控制核心通过 g_dy 与 dy_ctrl_* / dy_learn_* / dy_mat_* 接口交互
 * ============================================================================ */
#include "app_ui.h"
#include "app_gfx.h"
#include "font_data.h"
#include <stdio.h>
#include <string.h>

#define MAX_MENU_ROWS 32U
#define VISIBLE_ROWS  7U

typedef enum {
    ROW_ACT = 0,
    ROW_NAV,
    ROW_OPT,
    ROW_NUM
} row_kind_t;

typedef struct {
    const char *label;
    row_kind_t  kind;
    uint8_t     is_back;
    uint8_t     id;
    int32_t     min_v;
    int32_t     max_v;
    int32_t     step_v;
    const char *unit;
    const char *const *opts;
    uint8_t     opt_cnt;
    const char *nav_val;
    int32_t    *val_i32;
    int16_t    *val_i16;
    uint16_t   *val_u16;
    uint8_t    *val_u8;
    int8_t     *val_i8;
} menu_row_t;

typedef struct {
    dy_screen_t scr;
    dy_screen_t cat_ret;
    dy_screen_t learn_ret;
    uint8_t     cur;
    uint8_t     off;
    uint8_t     edit;
    uint8_t     cat;
    uint8_t     pk_mat;
    uint8_t     learn_mat;
    uint16_t    learn_d_mm;
    uint8_t     learn_proc;
    int16_t     learn_temper_c;
    int16_t     learn_hrc;
    int16_t     learn_base_pred;
    uint8_t     pause_dlg;
    uint8_t     pause_sel;
    uint8_t     repeat_dlg;
    uint8_t     repeat_sel;
    uint8_t     repeat_mode;
    uint8_t     dirty_full;
    uint8_t     dirty_hdr;
    uint8_t     dirty_ft;

    /* Snapshot for dirty detection */
    uint8_t         last_running;
    uint8_t         last_paused;
    uint8_t         last_wait;
    uint8_t         last_done;
    uint8_t         last_door;
    uint8_t         last_heat;
    uint8_t         last_tc1_fault;
    uint8_t         last_alarm_still;
    dy_alarm_code_t last_alarm;
    int16_t         last_pv;
    int16_t         last_sp;
    uint16_t        last_out;
    uint8_t         last_step;
    uint32_t        last_hold_s;
    uint32_t        last_elapsed_min;
    uint16_t        last_hist_cnt;
    uint8_t         last_toast_on;
    uint32_t        last_toast_seq;
    uint32_t        last_blink_half_s;
} dy_ui_state_t;

static dy_ui_state_t s_ui;
static menu_row_t    s_rows[MAX_MENU_ROWS];
static uint8_t       s_row_cnt;

static const char *const OPT_SHAPE[2]    = { "方块", "圆棒" };
static const char *const OPT_PROCTYPE[4] = { "仅淬火", "淬火+回火", "调质", "退火" };
static const char *const OPT_LEARN_PROC[3] = { "仅淬火", "淬火+回火", "调质" };
static const char *const OPT_ANNMODE[DY_ANN_COUNT] = {
    "完全退火", "球化退火", "软化退火", "去应力", "再结晶", "等温退火"
};
static const char *const OPT_ONOFF[2]    = { "关", "开" };
static const char *const OPT_YESNO[2]    = { "否", "是" };
static const char *const OPT_REC[2]      = { "停止", "继续" };

static const char *const TILE_SUBS[3] = {
    "160种材料，淬火/回火/退火",
    "淬火、回火参数全部自定义",
    "超温、退火、硬度学习与校准"
};

enum {
    ACT_GOTO_AUTO = 1,
    ACT_GOTO_MANUAL,
    ACT_GOTO_SET,
    ACT_GOTO_LEARN,
    ACT_OPEN_CAT,
    ACT_LEARN_OPEN_CAT,
    ACT_SELECT_CAT,
    ACT_SELECT_MAT,
    ACT_PICK_MAT,
    ACT_LEARN_SAVE,
    ACT_LEARN_CLEAR,
    ACT_START_RUN,
    ACT_FACTORY_RESET,
    ACT_BACK
};

enum {
    CHG_NONE = 0,
    CHG_AUTO_H,
    CHG_AUTO_DEF,
    CHG_AUTO_HRC,
    CHG_AUTO_TT,
    CHG_AUTO_ANN_MODE,
    CHG_AUTO_ANN,
    CHG_MANUAL_TEMP,
    CHG_SET_HRC_CORR,
    CHG_SET_ANN,
    CHG_SET_LEARN,
    CHG_LEARN_PROC,
    CHG_LEARN_BASE,
    CHG_SET_VOL,
    CHG_SET_BRIGHT
};

static uint8_t s_row_chg[MAX_MENU_ROWS];

static inline uint8_t safe_mat_idx(uint8_t idx)
{
    return (idx < DY_MAT_COUNT) ? idx : 0U;
}

static inline uint8_t safe_cat_idx(uint8_t idx)
{
    return (idx < DY_CAT_COUNT) ? idx : 0U;
}

static void fmt_signed_x10(char *buf, size_t n, int16_t val_x10)
{
    int16_t av = (val_x10 < 0) ? (int16_t)(-val_x10) : val_x10;
    snprintf(buf, n, "%c%d.%d", (val_x10 < 0) ? '-' : '+', (int)(av / 10), (int)(av % 10));
}

static void ui_go(dy_screen_t scr)
{
    s_ui.scr        = scr;
    s_ui.cur        = 0U;
    s_ui.off        = 0U;
    s_ui.edit       = 0U;
    s_ui.repeat_dlg = 0U;
    s_ui.dirty_full = 1U;
    s_ui.dirty_hdr  = 1U;
    s_ui.dirty_ft   = 1U;
}

static void ui_up(void)
{
    dy_screen_t parent = DY_SCR_HOME;
    switch (s_ui.scr) {
    case DY_SCR_CAT:
        parent = (s_ui.cat_ret == DY_SCR_LEARN) ? DY_SCR_LEARN : DY_SCR_AUTO;
        break;
    case DY_SCR_MAT:   parent = DY_SCR_CAT;   break;
    case DY_SCR_MDET:  parent = DY_SCR_MAT;   break;
    case DY_SCR_LEARN: parent = s_ui.learn_ret; break;
    case DY_SCR_AUTO:
    case DY_SCR_MANUAL:
    case DY_SCR_SET:
    default:           parent = DY_SCR_HOME;  break;
    }

    if (s_ui.scr == DY_SCR_SET || s_ui.scr == DY_SCR_AUTO ||
        s_ui.scr == DY_SCR_MANUAL || s_ui.scr == DY_SCR_LEARN) {
        dy_ctrl_save_settings_if_dirty();
    }
    ui_go(parent);
    if (parent == DY_SCR_CAT) {
        s_ui.cur = safe_cat_idx(s_ui.cat);
    } else if (parent == DY_SCR_MAT) {
        uint8_t ci    = safe_cat_idx(s_ui.cat);
        uint8_t first = DY_CATS[ci].first_mat;
        if (s_ui.pk_mat >= first && s_ui.pk_mat < (uint8_t)(first + DY_CATS[ci].mat_count)) {
            s_ui.cur = (uint8_t)(s_ui.pk_mat - first);
        }
    }
}

static void open_repeat_dlg(uint8_t mode)
{
    s_ui.repeat_dlg  = 1U;
    s_ui.repeat_sel  = 0U;
    s_ui.repeat_mode = mode;
    s_ui.dirty_full  = 1U;
    s_ui.dirty_ft    = 1U;
}

static void update_learn_base_pred(void)
{
    uint8_t mi = safe_mat_idx(s_ui.learn_mat);
    int16_t base_hrc;
    if (s_ui.learn_proc == DY_PROC_QUENCH_TEMPER) {
        if (s_ui.learn_temper_c < 150) { s_ui.learn_temper_c = 150; }
        else if (s_ui.learn_temper_c > 500) { s_ui.learn_temper_c = 500; }
        base_hrc = dy_mat_hrc_of_temp(mi, s_ui.learn_temper_c);
    } else if (s_ui.learn_proc == DY_PROC_QT) {
        if (s_ui.learn_temper_c < 500) { s_ui.learn_temper_c = 500; }
        else if (s_ui.learn_temper_c > 650) { s_ui.learn_temper_c = 650; }
        base_hrc = dy_mat_hrc_of_temp(mi, s_ui.learn_temper_c);
    } else {
        base_hrc = dy_mat_quench_hrc(mi);
    }
    if (base_hrc < 12) { base_hrc = 12; }
    else if (base_hrc > 70) { base_hrc = 70; }
    s_ui.learn_base_pred = base_hrc;
}

static void open_learn_screen(uint8_t mat_idx, uint16_t d_mm, uint8_t proc_type,
                              int16_t temper_c, dy_screen_t ret_scr)
{
    dy_learn_stats_t st;
    int16_t init_hrc;
    int8_t corr;

    mat_idx = safe_mat_idx(mat_idx);
    if (d_mm < 1U) {
        d_mm = 20U;
    }
    if (proc_type != DY_PROC_QUENCH_TEMPER && proc_type != DY_PROC_QT) {
        proc_type = DY_PROC_QUENCH_ONLY;
        temper_c  = DY_MATS[mat_idx].def_temper_c;
    }

    s_ui.learn_mat      = mat_idx;
    s_ui.learn_d_mm     = d_mm;
    s_ui.learn_proc     = proc_type;
    s_ui.learn_temper_c = temper_c;
    update_learn_base_pred();

    dy_learn_eval(mat_idx, d_mm, g_dy.cfg.learn_win, &st);
    corr = (g_dy.cfg.learn_en && st.sample_cnt > 0U) ? st.corr_hrc : g_dy.cfg.hrc_corr;
    init_hrc = (int16_t)(s_ui.learn_base_pred + corr);
    if (init_hrc < 12) { init_hrc = 12; }
    if (init_hrc > 70) { init_hrc = 70; }

    s_ui.learn_hrc = init_hrc;
    s_ui.learn_ret = ret_scr;
    ui_go(DY_SCR_LEARN);
}

static void add_act(const char *label, uint8_t id, uint8_t is_back)
{
    menu_row_t *r;
    if (s_row_cnt >= MAX_MENU_ROWS) {
        return;
    }
    r = &s_rows[s_row_cnt];
    memset(r, 0, sizeof(*r));
    r->label   = label;
    r->kind    = ROW_ACT;
    r->id      = id;
    r->is_back = is_back;
    s_row_chg[s_row_cnt] = CHG_NONE;
    s_row_cnt++;
}

static void add_nav(const char *label, const char *val_str, uint8_t id)
{
    menu_row_t *r;
    if (s_row_cnt >= MAX_MENU_ROWS) {
        return;
    }
    r = &s_rows[s_row_cnt];
    memset(r, 0, sizeof(*r));
    r->label   = label;
    r->kind    = ROW_NAV;
    r->nav_val = val_str;
    r->id      = id;
    s_row_chg[s_row_cnt] = CHG_NONE;
    s_row_cnt++;
}

static void add_opt_u8(const char *label, uint8_t *ptr, const char *const *opts,
                       uint8_t cnt, uint8_t chg_id)
{
    menu_row_t *r;
    if (s_row_cnt >= MAX_MENU_ROWS) {
        return;
    }
    r = &s_rows[s_row_cnt];
    memset(r, 0, sizeof(*r));
    r->label   = label;
    r->kind    = ROW_OPT;
    r->val_u8  = ptr;
    r->opts    = opts;
    r->opt_cnt = cnt;
    r->min_v   = 0;
    r->max_v   = (int32_t)cnt - 1;
    r->step_v  = 1;
    s_row_chg[s_row_cnt] = chg_id;
    s_row_cnt++;
}

static void add_num_u16(const char *label, uint16_t *ptr, int32_t mn, int32_t mx,
                        int32_t st, const char *unit, uint8_t chg_id, uint8_t id)
{
    menu_row_t *r;
    if (s_row_cnt >= MAX_MENU_ROWS) {
        return;
    }
    r = &s_rows[s_row_cnt];
    memset(r, 0, sizeof(*r));
    r->label   = label;
    r->kind    = ROW_NUM;
    r->val_u16 = ptr;
    r->min_v   = mn;
    r->max_v   = mx;
    r->step_v  = st;
    r->unit    = unit;
    r->id      = id;
    s_row_chg[s_row_cnt] = chg_id;
    s_row_cnt++;
}

static void add_num_i16(const char *label, int16_t *ptr, int32_t mn, int32_t mx,
                        int32_t st, const char *unit, uint8_t chg_id)
{
    menu_row_t *r;
    if (s_row_cnt >= MAX_MENU_ROWS) {
        return;
    }
    r = &s_rows[s_row_cnt];
    memset(r, 0, sizeof(*r));
    r->label   = label;
    r->kind    = ROW_NUM;
    r->val_i16 = ptr;
    r->min_v   = mn;
    r->max_v   = mx;
    r->step_v  = st;
    r->unit    = unit;
    s_row_chg[s_row_cnt] = chg_id;
    s_row_cnt++;
}

static void add_num_i8(const char *label, int8_t *ptr, int32_t mn, int32_t mx,
                       int32_t st, const char *unit, uint8_t chg_id)
{
    menu_row_t *r;
    if (s_row_cnt >= MAX_MENU_ROWS) {
        return;
    }
    r = &s_rows[s_row_cnt];
    memset(r, 0, sizeof(*r));
    r->label  = label;
    r->kind   = ROW_NUM;
    r->val_i8 = ptr;
    r->min_v  = mn;
    r->max_v  = mx;
    r->step_v = st;
    r->unit   = unit;
    s_row_chg[s_row_cnt] = chg_id;
    s_row_cnt++;
}

static void add_num_u8_id(const char *label, uint8_t *ptr, int32_t mn, int32_t mx,
                          int32_t st, const char *unit, uint8_t chg_id, uint8_t id)
{
    menu_row_t *r;
    if (s_row_cnt >= MAX_MENU_ROWS) {
        return;
    }
    r = &s_rows[s_row_cnt];
    memset(r, 0, sizeof(*r));
    r->label  = label;
    r->kind   = ROW_NUM;
    r->val_u8 = ptr;
    r->min_v  = mn;
    r->max_v  = mx;
    r->step_v = st;
    r->unit   = unit;
    r->id     = id;
    s_row_chg[s_row_cnt] = chg_id;
    s_row_cnt++;
}

static void add_num_u8(const char *label, uint8_t *ptr, int32_t mn, int32_t mx,
                       int32_t st, const char *unit, uint8_t chg_id)
{
    add_num_u8_id(label, ptr, mn, mx, st, unit, chg_id, 0U);
}

static const char *back_label(void)
{
    switch (s_ui.scr) {
    case DY_SCR_CAT:
    case DY_SCR_MAT:
    case DY_SCR_MDET:
    case DY_SCR_LEARN:
        return "◀ 返回上一级";
    default:
        return "◀ 返回主界面";
    }
}

static void build_menu(void)
{
    dy_auto_cfg_t   *a = &g_dy.cfg.auto_cfg;
    dy_manual_cfg_t *m = &g_dy.cfg.manual_cfg;
    dy_settings_t   *p = &g_dy.cfg;
    uint8_t i;

    s_row_cnt = 0U;

    switch (s_ui.scr) {
    case DY_SCR_HOME:
        add_act("自动模式", ACT_GOTO_AUTO, 0U);
        add_act("手动模式", ACT_GOTO_MANUAL, 0U);
        add_act("参数设置", ACT_GOTO_SET, 0U);
        break;

    case DY_SCR_CAT:
        for (i = 0U; i < DY_CAT_COUNT; i++) {
            add_nav(DY_CATS[i].name, NULL, ACT_SELECT_CAT);
        }
        add_act(back_label(), ACT_BACK, 1U);
        break;

    case DY_SCR_MAT: {
        uint8_t ci    = safe_cat_idx(s_ui.cat);
        uint8_t first = DY_CATS[ci].first_mat;
        uint8_t cnt   = DY_CATS[ci].mat_count;
        for (i = 0U; i < cnt; i++) {
            add_nav(DY_MATS[first + i].name, NULL, ACT_SELECT_MAT);
        }
        add_act(back_label(), ACT_BACK, 1U);
        break;
    }

    case DY_SCR_MDET:
        add_act("✔ 选用此材料", ACT_PICK_MAT, 0U);
        add_act(back_label(), ACT_BACK, 1U);
        break;

    case DY_SCR_AUTO:
        add_nav("材料", DY_MATS[safe_mat_idx(a->mat_idx)].name, ACT_OPEN_CAT);
        add_opt_u8("形状", &a->shape, OPT_SHAPE, 2U, CHG_AUTO_H);
        if (a->shape == DY_SHAPE_ROUND) {
            add_num_u16("直径", &a->dia_mm, 5, 300, 1, "mm", CHG_AUTO_H, 0U);
            add_num_u16("长度", &a->rnd_len, 5, 1000, 1, "mm", CHG_AUTO_H, 0U);
        } else {
            add_num_u16("长", &a->len_mm, 5, 1000, 1, "mm", CHG_AUTO_H, 0U);
            add_num_u16("宽", &a->wid_mm, 5, 1000, 1, "mm", CHG_AUTO_H, 0U);
            add_num_u16("高", &a->hei_mm, 5, 1000, 1, "mm", CHG_AUTO_H, 0U);
        }
        add_num_u16("数量", &a->count, 1, 200, 1, "件", CHG_AUTO_H, 0U);
        add_opt_u8("工艺类型", &a->proc_type, OPT_PROCTYPE, 4U, CHG_AUTO_DEF);
        if (a->proc_type == DY_PROC_ANNEAL) {
            int32_t ann_min_c = (a->anneal_mode == DY_ANN_ISO) ? 450 : 300;
            add_opt_u8("退火方式", &a->anneal_mode, OPT_ANNMODE, DY_ANN_COUNT, CHG_AUTO_ANN_MODE);
            add_num_i16("退火温度", &a->anneal_c, ann_min_c, 950, 5, "℃", CHG_AUTO_ANN);
            add_num_u16("退火保温", &a->anneal_min, 15, 600, 5, "分", CHG_NONE, 0U);
            if (a->anneal_mode == DY_ANN_ISO) {
                add_num_i16("等温温度", &a->iso_c, 400, 750, 5, "℃", CHG_AUTO_ANN);
                add_num_u16("等温保温", &a->iso_min, 15, 600, 5, "分", CHG_NONE, 0U);
            }
            add_num_i16("出炉温度", &a->anneal_cool_c, 150, 650, 10, "℃", CHG_AUTO_ANN);
        } else if (a->proc_type > 0U) {
            dy_geom_t g;
            int8_t eff_corr;
            int16_t hmin, hmax;
            dy_calc_geom(a, &g);
            eff_corr = dy_ctrl_eff_hrc_corr(a->mat_idx, g.d_mm);
            dy_mat_hrc_range(a->mat_idx, a->proc_type, eff_corr, &hmin, &hmax);
            add_num_i16("目标硬度", &a->target_hrc, hmin, hmax, 1, "HRC", CHG_AUTO_HRC);
            add_num_i16("回火温度", &a->temper_c,
                        (a->proc_type == DY_PROC_QT) ? 500 : 150,
                        (a->proc_type == DY_PROC_QT) ? 650 : 500,
                        5, "℃", CHG_AUTO_TT);
            add_num_u16("回火保温", &a->temper_min, 10, 600, 5, "分", CHG_NONE, 0U);
        }
        add_act("▶ 开始运行", ACT_START_RUN, 0U);
        add_act(back_label(), ACT_BACK, 1U);
        break;

    case DY_SCR_MANUAL:
        add_opt_u8("预热", &m->preheat, OPT_ONOFF, 2U, CHG_MANUAL_TEMP);
        if (m->preheat) {
            int32_t pre_max = (m->quench_c < 800) ? (int32_t)m->quench_c : 800;
            if (pre_max < 100) { pre_max = 100; }
            add_num_i16("预热温度", &m->preheat_c, 100, pre_max, 10, "℃", CHG_MANUAL_TEMP);
            add_num_u16("预热保温", &m->preheat_min, 0, 600, 5, "分", CHG_NONE, 0U);
        }
        add_num_i16("淬火温度", &m->quench_c, 100, 1000, 5, "℃", CHG_MANUAL_TEMP);
        add_num_u16("升温速率", &m->rate_c_min, 0, 50, 1, "℃/分", CHG_NONE, 1U);
        add_num_u16("淬火保温", &m->quench_min, 1, 600, 1, "分", CHG_NONE, 0U);
        add_opt_u8("回火处理", &m->do_temper, OPT_YESNO, 2U, CHG_MANUAL_TEMP);
        if (m->do_temper) {
            int32_t tmp_max = (m->quench_c < 700) ? (int32_t)m->quench_c : 700;
            if (tmp_max < 100) { tmp_max = 100; }
            add_num_i16("回火温度", &m->temper_c, 100, tmp_max, 5, "℃", CHG_MANUAL_TEMP);
            add_num_u16("回火保温", &m->temper_min, 1, 600, 5, "分", CHG_NONE, 0U);
        }
        add_act("▶ 开始运行", ACT_START_RUN, 0U);
        add_act(back_label(), ACT_BACK, 1U);
        break;

    case DY_SCR_SET:
        add_nav("实测硬度录入", NULL, ACT_GOTO_LEARN);
        add_opt_u8("硬度自学习", &p->learn_en, OPT_ONOFF, 2U, CHG_SET_LEARN);
        add_num_u8("学习次数", &p->learn_win, DY_LEARN_MIN_WIN, DY_LEARN_MAX_WIN, 1, "次", CHG_SET_LEARN);
        add_num_i16("退火出炉", &p->anneal_cool_c, 150, 600, 10, "℃", CHG_SET_ANN);
        add_num_u8_id("退火保温倍", &p->anneal_hold_x10, 10, 25, 1, "倍", CHG_SET_ANN, 2U);
        add_num_u16("退火冷速", &p->anneal_cool_rate, 0, 300, 10, "℃/h", CHG_NONE, 4U);
        add_num_i16("超温报警", &p->over_c, 900, 1050, 5, "℃", CHG_NONE);
        add_num_i16("温度校准", &p->cal_c, -50, 50, 1, "℃", CHG_NONE);
        add_num_i8("硬度修正", &p->hrc_corr, -10, 10, 1, "HRC", CHG_SET_HRC_CORR);
        add_num_u8("到温偏差", &p->band_c, 1, 20, 1, "℃", CHG_NONE);
        add_opt_u8("断电恢复", &p->power_rec, OPT_REC, 2U, CHG_NONE);
        add_num_u8_id("蜂鸣音量", &p->buzz_vol, 0, 100, 10, "%", CHG_SET_VOL, 3U);
        add_num_u8("屏幕亮度", &p->lcd_bright, 10, 100, 10, "%", CHG_SET_BRIGHT);
        add_opt_u8("监视热电偶", &p->mon_tc, OPT_ONOFF, 2U, CHG_NONE);
        add_num_u16("PID比例Kp", &p->pid_kp_x10, 1, 200, 1, "%/℃", CHG_NONE, 2U);
        add_num_u16("PID积分Ti", &p->pid_ti_s, 0, 3600, 10, "秒", CHG_NONE, 0U);
        add_num_u16("PID微分Td", &p->pid_td_s, 0, 600, 5, "秒", CHG_NONE, 0U);
        add_act("恢复出厂", ACT_FACTORY_RESET, 0U);
        add_act(back_label(), ACT_BACK, 1U);
        break;

    case DY_SCR_LEARN:
        add_nav("材料", DY_MATS[safe_mat_idx(s_ui.learn_mat)].name, ACT_LEARN_OPEN_CAT);
        add_opt_u8("工艺基准", &s_ui.learn_proc, OPT_LEARN_PROC, 3U, CHG_LEARN_PROC);
        if (s_ui.learn_proc > 0U) {
            add_num_i16("回火温度", &s_ui.learn_temper_c,
                        (s_ui.learn_proc == DY_PROC_QT) ? 500 : 150,
                        (s_ui.learn_proc == DY_PROC_QT) ? 650 : 500,
                        5, "℃", CHG_LEARN_BASE);
        }
        add_num_u16("工件厚度", &s_ui.learn_d_mm, 1, 1000, 1, "mm", CHG_NONE, 0U);
        add_num_i16("实测硬度", &s_ui.learn_hrc, 12, 70, 1, "HRC", CHG_NONE);
        add_act("✔ 保存本次学习", ACT_LEARN_SAVE, 0U);
        add_act("清除此料记录", ACT_LEARN_CLEAR, 0U);
        add_act(back_label(), ACT_BACK, 1U);
        break;

    case DY_SCR_RUN:
    default:
        break;
    }

    if (s_row_cnt > 0U && s_ui.cur >= s_row_cnt) {
        s_ui.cur = (uint8_t)(s_row_cnt - 1U);
    }
    if (s_ui.cur < s_ui.off) {
        s_ui.off = s_ui.cur;
    }
    if (s_ui.cur >= (uint8_t)(s_ui.off + VISIBLE_ROWS)) {
        s_ui.off = (uint8_t)(s_ui.cur - VISIBLE_ROWS + 1U);
    }
}

static void apply_row_change(uint8_t chg_id)
{
    dy_auto_cfg_t *a = &g_dy.cfg.auto_cfg;
    dy_geom_t g;
    int8_t eff_corr;

    switch (chg_id) {
    case CHG_AUTO_H:
        if (a->proc_type == DY_PROC_ANNEAL) {
            int16_t cur_ann  = a->anneal_c;
            int16_t cur_iso  = a->iso_c;
            int16_t cur_cool = a->anneal_cool_c;
            uint8_t cur_mode = a->anneal_mode;
            dy_auto_apply_anneal_mode(a, cur_mode, g_dy.cfg.anneal_cool_c, g_dy.cfg.anneal_hold_x10);
            a->anneal_c      = cur_ann;
            a->iso_c         = cur_iso;
            a->anneal_cool_c = cur_cool;
        } else {
            dy_auto_update_temper_hold(a);
        }
        break;
    case CHG_AUTO_DEF:
        if (a->proc_type == DY_PROC_ANNEAL) {
            a->do_temper = 0U;
            dy_auto_apply_anneal_defaults(a, g_dy.cfg.anneal_cool_c, g_dy.cfg.anneal_hold_x10);
        } else {
            dy_calc_geom(a, &g);
            eff_corr = dy_ctrl_eff_hrc_corr(a->mat_idx, g.d_mm);
            dy_auto_apply_defaults(a, eff_corr);
        }
        break;
    case CHG_AUTO_HRC:
        dy_calc_geom(a, &g);
        eff_corr = dy_ctrl_eff_hrc_corr(a->mat_idx, g.d_mm);
        dy_auto_on_hrc_changed(a, eff_corr);
        break;
    case CHG_AUTO_TT:
    case CHG_SET_HRC_CORR:
    case CHG_SET_LEARN:
        if (a->proc_type != DY_PROC_ANNEAL && a->proc_type > 0U) {
            dy_calc_geom(a, &g);
            eff_corr = dy_ctrl_eff_hrc_corr(a->mat_idx, g.d_mm);
            dy_auto_on_temper_changed(a, eff_corr);
        }
        break;
    case CHG_AUTO_ANN_MODE:
        dy_auto_apply_anneal_mode(a, a->anneal_mode,
                                  g_dy.cfg.anneal_cool_c, g_dy.cfg.anneal_hold_x10);
        break;
    case CHG_AUTO_ANN:
        if (a->anneal_mode == DY_ANN_ISO) {
            if (a->anneal_c < 450) {
                a->anneal_c = 450;
            }
            if (a->iso_c > (int16_t)(a->anneal_c - 50)) {
                a->iso_c = (int16_t)(a->anneal_c - 50);
            }
            if (a->anneal_cool_c > (int16_t)(a->iso_c - 30)) {
                a->anneal_cool_c = (a->iso_c > 180) ? (int16_t)(a->iso_c - 30) : 150;
            }
        } else if (a->anneal_cool_c > (int16_t)(a->anneal_c - 50)) {
            a->anneal_cool_c = (a->anneal_c > 200) ? (int16_t)(a->anneal_c - 50) : 150;
        }
        break;
    case CHG_MANUAL_TEMP: {
        dy_manual_cfg_t *m = &g_dy.cfg.manual_cfg;
        if (m->preheat && m->preheat_c > m->quench_c) {
            m->preheat_c = m->quench_c;
        }
        if (m->do_temper && m->temper_c > m->quench_c) {
            m->temper_c = m->quench_c;
        }
        break;
    }
    case CHG_SET_ANN:
        dy_auto_apply_anneal_mode(a, a->anneal_mode,
                                  g_dy.cfg.anneal_cool_c, g_dy.cfg.anneal_hold_x10);
        break;
    case CHG_LEARN_PROC: {
        uint8_t mi = safe_mat_idx(s_ui.learn_mat);
        s_ui.learn_temper_c = DY_MATS[mi].def_temper_c;
        update_learn_base_pred();
        {
            dy_learn_stats_t lst;
            int8_t corr;
            dy_learn_eval(mi, s_ui.learn_d_mm, g_dy.cfg.learn_win, &lst);
            corr = (g_dy.cfg.learn_en && lst.sample_cnt > 0U) ? lst.corr_hrc : g_dy.cfg.hrc_corr;
            s_ui.learn_hrc = (int16_t)(s_ui.learn_base_pred + corr);
            if (s_ui.learn_hrc < 12) { s_ui.learn_hrc = 12; }
            else if (s_ui.learn_hrc > 70) { s_ui.learn_hrc = 70; }
        }
        break;
    }
    case CHG_LEARN_BASE:
        update_learn_base_pred();
        break;
    case CHG_SET_VOL:
        dy_ctrl_preview_volume();
        break;
    case CHG_SET_BRIGHT:
        dy_ctrl_apply_brightness();
        break;
    default:
        break;
    }
}

static void change_row_value(uint8_t idx, int16_t dir, uint8_t accel)
{
    menu_row_t *r = &s_rows[idx];
    if (r->kind == ROW_OPT && r->val_u8) {
        int32_t v = (int32_t)(*r->val_u8) + (dir > 0 ? 1 : -1);
        while (v < 0) { v += (int32_t)r->opt_cnt; }
        *r->val_u8 = (uint8_t)(v % (int32_t)r->opt_cnt);
    } else if (r->kind == ROW_NUM) {
        int32_t cur = 0;
        int32_t step = (dir > 0 ? 1 : -1) * r->step_v * (int32_t)accel;
        if (r->val_i16) { cur = *r->val_i16; }
        else if (r->val_u16) { cur = *r->val_u16; }
        else if (r->val_u8) { cur = *r->val_u8; }
        else if (r->val_i8) { cur = *r->val_i8; }

        cur += step;
        if (cur < r->min_v) { cur = r->min_v; }
        if (cur > r->max_v) { cur = r->max_v; }

        if (r->val_i16) { *r->val_i16 = (int16_t)cur; }
        else if (r->val_u16) { *r->val_u16 = (uint16_t)cur; }
        else if (r->val_u8) { *r->val_u8 = (uint8_t)cur; }
        else if (r->val_i8) { *r->val_i8 = (int8_t)cur; }
    }
    apply_row_change(s_row_chg[idx]);
    s_ui.dirty_full = 1U;
}

static void exec_action(uint8_t idx)
{
    const menu_row_t *r = &s_rows[idx];
    switch (r->id) {
    case ACT_GOTO_AUTO:   ui_go(DY_SCR_AUTO);   break;
    case ACT_GOTO_MANUAL: ui_go(DY_SCR_MANUAL); break;
    case ACT_GOTO_SET:    ui_go(DY_SCR_SET);    break;
    case ACT_GOTO_LEARN: {
        dy_geom_t g;
        dy_calc_geom(&g_dy.cfg.auto_cfg, &g);
        open_learn_screen(g_dy.cfg.auto_cfg.mat_idx, g.d_mm,
                          g_dy.cfg.auto_cfg.proc_type, g_dy.cfg.auto_cfg.temper_c,
                          DY_SCR_SET);
        break;
    }
    case ACT_OPEN_CAT:
        s_ui.cat_ret = DY_SCR_AUTO;
        s_ui.cat     = DY_MATS[safe_mat_idx(g_dy.cfg.auto_cfg.mat_idx)].cat_idx;
        ui_go(DY_SCR_CAT);
        s_ui.cur = s_ui.cat;
        break;
    case ACT_LEARN_OPEN_CAT:
        s_ui.cat_ret = DY_SCR_LEARN;
        s_ui.cat     = DY_MATS[safe_mat_idx(s_ui.learn_mat)].cat_idx;
        ui_go(DY_SCR_CAT);
        s_ui.cur = s_ui.cat;
        break;
    case ACT_SELECT_CAT:
        s_ui.cat = safe_cat_idx(idx);
        ui_go(DY_SCR_MAT);
        {
            uint8_t ci    = safe_cat_idx(s_ui.cat);
            uint8_t first = DY_CATS[ci].first_mat;
            uint8_t cur_m = (s_ui.cat_ret == DY_SCR_LEARN) ? s_ui.learn_mat : g_dy.cfg.auto_cfg.mat_idx;
            if (cur_m >= first && cur_m < (uint8_t)(first + DY_CATS[ci].mat_count)) {
                s_ui.cur = (uint8_t)(cur_m - first);
            }
        }
        break;
    case ACT_SELECT_MAT:
        s_ui.pk_mat = safe_mat_idx((uint8_t)(DY_CATS[safe_cat_idx(s_ui.cat)].first_mat + idx));
        ui_go(DY_SCR_MDET);
        break;
    case ACT_PICK_MAT:
        if (s_ui.cat_ret == DY_SCR_LEARN) {
            uint8_t mi = safe_mat_idx(s_ui.pk_mat);
            uint8_t proc_t = (mi == g_dy.cfg.auto_cfg.mat_idx)
                                 ? g_dy.cfg.auto_cfg.proc_type
                                 : DY_PROC_QUENCH_TEMPER;
            int16_t tc     = (mi == g_dy.cfg.auto_cfg.mat_idx)
                                 ? g_dy.cfg.auto_cfg.temper_c
                                 : DY_MATS[mi].def_temper_c;
            open_learn_screen(mi, s_ui.learn_d_mm, proc_t, tc, s_ui.learn_ret);
        } else {
            dy_geom_t g;
            int8_t eff_corr;
            g_dy.cfg.auto_cfg.mat_idx = s_ui.pk_mat;
            dy_calc_geom(&g_dy.cfg.auto_cfg, &g);
            eff_corr = dy_ctrl_eff_hrc_corr(s_ui.pk_mat, g.d_mm);
            dy_auto_apply_defaults(&g_dy.cfg.auto_cfg, eff_corr);
            dy_auto_apply_anneal_defaults(&g_dy.cfg.auto_cfg,
                                          g_dy.cfg.anneal_cool_c, g_dy.cfg.anneal_hold_x10);
            ui_go(DY_SCR_AUTO);
        }
        break;
    case ACT_LEARN_SAVE: {
        dy_learn_stats_t st;
        char msg[48];
        char sbuf[16];
        if (dy_learn_record(s_ui.learn_mat, s_ui.learn_d_mm,
                            (uint8_t)s_ui.learn_hrc, s_ui.learn_base_pred)) {
            dy_learn_eval(s_ui.learn_mat, s_ui.learn_d_mm, g_dy.cfg.learn_win, &st);
            if (s_ui.learn_mat == g_dy.cfg.auto_cfg.mat_idx &&
                g_dy.cfg.auto_cfg.proc_type != DY_PROC_ANNEAL &&
                g_dy.cfg.auto_cfg.proc_type > 0U) {
                dy_geom_t g;
                dy_calc_geom(&g_dy.cfg.auto_cfg, &g);
                dy_auto_on_temper_changed(&g_dy.cfg.auto_cfg,
                                          dy_ctrl_eff_hrc_corr(s_ui.learn_mat, g.d_mm));
            }
            fmt_signed_x10(sbuf, sizeof(sbuf), st.avg_err_x10);
            snprintf(msg, sizeof(msg), "已存第%u/%u次 · 均值差%s",
                     (unsigned)st.sample_cnt, (unsigned)st.win_n, sbuf);
            dy_ctrl_toast(msg);
        } else {
            dy_ctrl_toast("学习记录写入失败");
        }
        s_ui.dirty_full = 1U;
        s_ui.dirty_ft   = 1U;
        break;
    }
    case ACT_LEARN_CLEAR:
        (void)dy_learn_clear_mat(s_ui.learn_mat);
        if (s_ui.learn_mat == g_dy.cfg.auto_cfg.mat_idx &&
            g_dy.cfg.auto_cfg.proc_type != DY_PROC_ANNEAL &&
            g_dy.cfg.auto_cfg.proc_type > 0U) {
            dy_geom_t g;
            dy_calc_geom(&g_dy.cfg.auto_cfg, &g);
            dy_auto_on_temper_changed(&g_dy.cfg.auto_cfg,
                                      dy_ctrl_eff_hrc_corr(s_ui.learn_mat, g.d_mm));
        }
        dy_ctrl_toast("已清除该材料学习记录");
        s_ui.dirty_full = 1U;
        s_ui.dirty_ft   = 1U;
        break;
    case ACT_START_RUN:
        if (dy_ctrl_start((s_ui.scr == DY_SCR_MANUAL) ? DY_MODE_MANUAL : DY_MODE_AUTO)) {
            s_ui.pause_dlg = 0U;
            ui_go(DY_SCR_RUN);
        }
        break;
    case ACT_FACTORY_RESET:
        dy_ctrl_factory_reset();
        s_ui.dirty_full = 1U;
        break;
    case ACT_BACK:
        ui_up();
        break;
    default:
        break;
    }
}

void dy_ui_init(void)
{
    memset(&s_ui, 0, sizeof(s_ui));
    s_ui.scr        = g_dy.running ? DY_SCR_RUN : DY_SCR_HOME;
    s_ui.cat_ret    = DY_SCR_AUTO;
    s_ui.learn_ret  = DY_SCR_SET;
    s_ui.learn_mat      = safe_mat_idx(g_dy.cfg.auto_cfg.mat_idx);
    s_ui.learn_d_mm     = 20U;
    s_ui.learn_proc     = DY_PROC_QUENCH_ONLY;
    s_ui.learn_temper_c = 200;
    s_ui.learn_hrc      = 50;
    s_ui.dirty_full = 1U;
    s_ui.dirty_hdr  = 1U;
    s_ui.dirty_ft   = 1U;
    build_menu();
}

void dy_ui_handle_event(const dy_event_t *evt)
{
    if (!evt || evt->type == DY_EVT_NONE) {
        return;
    }

    if (g_dy.alarm != DY_ALARM_NONE) {
        s_ui.repeat_dlg = 0U;
        if ((evt->type == DY_EVT_STOP || evt->type == DY_EVT_ENC_CLICK) && dy_ctrl_ack_alarm()) {
            ui_go(DY_SCR_HOME);
        }
        s_ui.dirty_ft = 1U;
        return;
    }

    if (s_ui.repeat_dlg) {
        if (evt->type == DY_EVT_ENC_DELTA) {
            s_ui.repeat_sel ^= 1U;
            s_ui.dirty_full = 1U;
        } else if (evt->type == DY_EVT_STOP || evt->type == DY_EVT_ENC_LONG) {
            s_ui.repeat_dlg = 0U;
            s_ui.dirty_full = 1U;
            s_ui.dirty_ft   = 1U;
        } else if (evt->type == DY_EVT_START ||
                   (evt->type == DY_EVT_ENC_CLICK && s_ui.repeat_sel == 0U)) {
            s_ui.repeat_dlg = 0U;
            if (dy_ctrl_start((dy_run_mode_t)s_ui.repeat_mode)) {
                s_ui.pause_dlg = 0U;
                ui_go(DY_SCR_RUN);
            } else {
                s_ui.dirty_full = 1U;
                s_ui.dirty_ft   = 1U;
            }
        } else if (evt->type == DY_EVT_ENC_CLICK) {
            s_ui.repeat_dlg = 0U;
            s_ui.dirty_full = 1U;
            s_ui.dirty_ft   = 1U;
        }
        return;
    }

    if (s_ui.scr == DY_SCR_RUN) {
        if (g_dy.done) {
            if (evt->type == DY_EVT_START) {
                open_repeat_dlg(g_dy.mode);
            } else if (evt->type == DY_EVT_ENC_CLICK &&
                       g_dy.mode == DY_MODE_AUTO &&
                       g_dy.proc.proc_type != DY_PROC_ANNEAL) {
                uint8_t  m_idx  = g_dy.proc.mat_idx;
                uint16_t d_mm   = g_dy.proc.geom.d_mm;
                uint8_t  ptype  = g_dy.proc.proc_type;
                int16_t  tc     = g_dy.proc.temper_c;
                dy_ctrl_finish_done();
                open_learn_screen(m_idx, d_mm, ptype, tc, DY_SCR_HOME);
            } else if (evt->type == DY_EVT_ENC_CLICK ||
                       evt->type == DY_EVT_ENC_LONG ||
                       evt->type == DY_EVT_STOP) {
                dy_ctrl_finish_done();
                ui_go(DY_SCR_HOME);
            }
            return;
        }
        if (s_ui.pause_dlg) {
            if (evt->type == DY_EVT_ENC_DELTA) {
                s_ui.pause_sel ^= 1U;
                s_ui.dirty_full = 1U;
            } else if (evt->type == DY_EVT_ENC_CLICK) {
                if (s_ui.pause_sel == 0U) {
                    s_ui.pause_dlg = 0U;
                    dy_ctrl_set_pause(0U);
                } else {
                    s_ui.pause_dlg = 0U;
                    dy_ctrl_stop_abort();
                    ui_go(DY_SCR_HOME);
                }
                s_ui.dirty_full = 1U;
            } else if (evt->type == DY_EVT_START) {
                s_ui.pause_dlg = 0U;
                dy_ctrl_set_pause(0U);
                s_ui.dirty_full = 1U;
            } else if (evt->type == DY_EVT_STOP) {
                /* 暂停弹窗下再按红色停止键：首次高亮“终止工艺”，再次按下直接终止并返回主页 */
                if (s_ui.pause_sel == 0U) {
                    s_ui.pause_sel  = 1U;
                    s_ui.dirty_full = 1U;
                } else {
                    s_ui.pause_dlg = 0U;
                    dy_ctrl_stop_abort();
                    ui_go(DY_SCR_HOME);
                }
            }
            return;
        }
        if (evt->type == DY_EVT_STOP) {
            s_ui.pause_dlg  = 1U;
            s_ui.pause_sel  = 0U;
            dy_ctrl_set_pause(1U);
            s_ui.dirty_full = 1U;
        } else if ((evt->type == DY_EVT_START || evt->type == DY_EVT_ENC_CLICK) && g_dy.wait_confirm) {
            dy_ctrl_confirm_wait();
            s_ui.dirty_full = 1U;
        }
        return;
    }

    /* Menu / Home screens */
    build_menu();
    if (evt->type == DY_EVT_ENC_LONG) {
        if (s_ui.edit) {
            s_ui.edit = 0U;
            s_ui.dirty_full = 1U;
        } else if (s_ui.scr != DY_SCR_HOME) {
            ui_up();
        }
        return;
    }
    if (evt->type == DY_EVT_START) {
        if (s_ui.scr == DY_SCR_AUTO || s_ui.scr == DY_SCR_MANUAL) {
            if (dy_ctrl_start((s_ui.scr == DY_SCR_MANUAL) ? DY_MODE_MANUAL : DY_MODE_AUTO)) {
                s_ui.pause_dlg = 0U;
                ui_go(DY_SCR_RUN);
            }
        } else if (s_ui.scr == DY_SCR_HOME) {
            open_repeat_dlg(g_dy.has_last_run ? g_dy.last_run_mode : (uint8_t)DY_MODE_AUTO);
        }
        return;
    }
    if (evt->type == DY_EVT_STOP) {
        if (s_ui.edit) {
            s_ui.edit = 0U;
            s_ui.dirty_full = 1U;
        } else if (s_ui.scr != DY_SCR_HOME) {
            ui_up();
        }
        return;
    }

    if (evt->type == DY_EVT_ENC_DELTA && s_row_cnt > 0U) {
        if (s_ui.edit) {
            change_row_value(s_ui.cur, evt->delta, evt->accel);
        } else {
            int32_t next = (int32_t)s_ui.cur + (evt->delta > 0 ? 1 : -1);
            while (next < 0) { next += (int32_t)s_row_cnt; }
            s_ui.cur = (uint8_t)(next % (int32_t)s_row_cnt);
            if (s_ui.cur < s_ui.off) { s_ui.off = s_ui.cur; }
            if (s_ui.cur >= (uint8_t)(s_ui.off + VISIBLE_ROWS)) {
                s_ui.off = (uint8_t)(s_ui.cur - VISIBLE_ROWS + 1U);
            }
            s_ui.dirty_full = 1U;
        }
    } else if (evt->type == DY_EVT_ENC_CLICK && s_row_cnt > 0U) {
        if (s_ui.edit) {
            s_ui.edit       = 0U;
            s_ui.dirty_full = 1U;
            s_ui.dirty_ft   = 1U;
        } else {
            const menu_row_t *r = &s_rows[s_ui.cur];
            if (r->kind == ROW_ACT || r->kind == ROW_NAV) {
                exec_action(s_ui.cur);
            } else {
                s_ui.edit       = 1U;
                s_ui.dirty_full = 1U;
                s_ui.dirty_ft   = 1U;
            }
        }
    }
}

static void draw_header(void)
{
    const char *scr_sub = NULL;
    const char *pill_txt = "待机";
    uint16_t pill_bg = DY_COL_GREEN_DK;
    uint16_t pill_fg = DY_COL_GREEN;
    uint16_t px;

    dy_gfx_fill_rect(0, 0, (int16_t)DY_LCD_W, 16, DY_COL_HD_TOP);
    dy_gfx_fill_rect(0, 16, (int16_t)DY_LCD_W, 15, DY_COL_HD_BOT);
    dy_gfx_fill_rect(0, 31, (int16_t)DY_LCD_W, 1, DY_COL_BORDER);

    dy_gfx_draw_logo_flame(8, 6);
    dy_gfx_draw_text(34, 7, "郸宇机械", &dy_font_16, DY_COL_TEXT, DY_COL_HD_TOP);
    dy_gfx_draw_text(104, 10, "淬火炉", &dy_font_12, DY_COL_MUTED, DY_COL_HD_TOP);

    if (g_dy.alarm != DY_ALARM_NONE) {
        pill_txt = "报警";
        pill_bg  = DY_COL_RED_DK;
        pill_fg  = DY_COL_RED_LIGHT;
    } else if (s_ui.scr == DY_SCR_RUN) {
        if (g_dy.done) {
            pill_txt = "完成";
        } else if (s_ui.pause_dlg || g_dy.paused || g_dy.door_open) {
            pill_txt = "暂停";
            pill_bg  = DY_COL_YELLOW_DK;
            pill_fg  = DY_COL_YELLOW;
        } else if (g_dy.wait_confirm) {
            pill_txt = "待确认";
            pill_bg  = DY_COL_YELLOW_DK;
            pill_fg  = DY_COL_YELLOW;
        } else {
            pill_txt = "运行";
            pill_bg  = DY_RGB565(0x4A, 0x2A, 0x0A);
            pill_fg  = DY_RGB565(0xFF, 0xA9, 0x4D);
        }
    }

    switch (s_ui.scr) {
    case DY_SCR_AUTO:   scr_sub = "自动模式"; break;
    case DY_SCR_MANUAL: scr_sub = "手动模式"; break;
    case DY_SCR_SET:    scr_sub = "参数设置"; break;
    case DY_SCR_CAT:    scr_sub = "材料类别"; break;
    case DY_SCR_MAT:    scr_sub = "选择材料"; break;
    case DY_SCR_MDET:   scr_sub = "材料明细"; break;
    case DY_SCR_LEARN:  scr_sub = "硬度学习"; break;
    case DY_SCR_RUN:    scr_sub = (g_dy.mode == DY_MODE_AUTO) ? "自动运行" : "手动运行"; break;
    default:            scr_sub = NULL; break;
    }

    /* Right side indicators */
    px = 448;
    dy_gfx_fill_circle(440, 16, 3,
                       dy_ctrl_is_heating_active() ? DY_COL_ORANGE : DY_COL_MUTED_DOT,
                       DY_COL_HD_TOP);
    dy_gfx_draw_text(447, 9, "加热", &dy_font_12, DY_COL_MUTED, DY_COL_HD_TOP);

    dy_gfx_fill_circle(394, 16, 3, g_dy.door_open ? DY_COL_RED : DY_COL_GREEN, DY_COL_HD_TOP);
    dy_gfx_draw_text(401, 9, "炉门", &dy_font_12, DY_COL_MUTED, DY_COL_HD_TOP);

    {
        uint16_t pw = (uint16_t)(dy_gfx_measure_text(pill_txt, &dy_font_12) + 16U);
        px = (uint16_t)(382U - pw);
        dy_gfx_fill_round_rect((int16_t)px, 6, (int16_t)pw, 20, 9, pill_bg, pill_bg, DY_COL_HD_TOP);
        dy_gfx_draw_text_center((int16_t)(px + (pw >> 1)), 9, pill_txt, &dy_font_12, pill_fg, pill_bg);
    }

    if (scr_sub) {
        dy_gfx_draw_text_right((int16_t)(px - 8), 9, scr_sub, &dy_font_12, DY_COL_MUTED, DY_COL_HD_TOP);
    }
}

static int16_t draw_keycap(int16_t x, const char *key, const char *desc, uint16_t key_bg)
{
    uint16_t kw = (uint16_t)(dy_gfx_measure_text(key, &dy_font_12) + 12U);
    uint16_t dw = dy_gfx_measure_text(desc, &dy_font_12);
    dy_gfx_fill_round_rect(x, 296, (int16_t)kw, 18, 4, key_bg, key_bg, DY_COL_FT_BG);
    dy_gfx_draw_text_center((int16_t)(x + (kw >> 1)), 298, key, &dy_font_12, DY_COL_TEXT, key_bg);
    dy_gfx_draw_text((int16_t)(x + kw + 5), 298, desc, &dy_font_12, DY_COL_SUBTEXT, DY_COL_FT_BG);
    return (int16_t)(x + kw + 5 + dw + 12);
}

static void draw_footer(void)
{
    int16_t x = 10;
    uint32_t now = dy_port_millis();

    dy_gfx_fill_rect(0, 290, (int16_t)DY_LCD_W, 1, DY_COL_BORDER);
    dy_gfx_fill_rect(0, 291, (int16_t)DY_LCD_W, 29, DY_COL_FT_BG);

    if (g_dy.toast_until_ms != 0UL && (int32_t)(g_dy.toast_until_ms - now) > 0) {
        dy_gfx_draw_text(10, 298, g_dy.toast_msg, &dy_font_12, DY_COL_YELLOW, DY_COL_FT_BG);
        return;
    }

    if (g_dy.alarm != DY_ALARM_NONE) {
        draw_keycap(x, "■", "复位", DY_COL_RED_KEY);
        return;
    }
    if (s_ui.repeat_dlg) {
        x = draw_keycap(x, "↻", "选择", DY_COL_BORDER);
        x = draw_keycap(x, "●/▶", "确认开始", DY_COL_GREEN_KEY);
        draw_keycap(x, "■", "取消", DY_COL_RED_KEY);
        return;
    }
    if (s_ui.scr == DY_SCR_RUN) {
        if (g_dy.done) {
            x = draw_keycap(x, "▶", "再次启动", DY_COL_GREEN_KEY);
            if (g_dy.mode == DY_MODE_AUTO && g_dy.proc.proc_type != DY_PROC_ANNEAL) {
                x = draw_keycap(x, "●", "录硬度", DY_COL_PR_KEY);
            }
            draw_keycap(x, "■", "返回", DY_COL_BORDER);
        } else if (s_ui.pause_dlg) {
            x = draw_keycap(x, "↻", "选择", DY_COL_BORDER);
            x = draw_keycap(x, "●", "确认", DY_COL_PR_KEY);
            draw_keycap(x, "▶", "继续", DY_COL_GREEN_KEY);
        } else {
            x = draw_keycap(x, "■", "暂停/终止", DY_COL_RED_KEY);
            if (g_dy.wait_confirm) {
                draw_keycap(x, "▶", "确认", DY_COL_GREEN_KEY);
            }
        }
        return;
    }

    if (s_ui.scr == DY_SCR_HOME) {
        x = draw_keycap(x, "↻", "选择", DY_COL_BORDER);
        x = draw_keycap(x, "●", "进入", DY_COL_PR_KEY);
        draw_keycap(x, "▶", "快捷再启", DY_COL_GREEN_KEY);
    } else if (s_ui.scr == DY_SCR_CAT || s_ui.scr == DY_SCR_MAT || s_ui.scr == DY_SCR_MDET) {
        x = draw_keycap(x, "↻", "选择", DY_COL_BORDER);
        x = draw_keycap(x, "●", "进入", DY_COL_PR_KEY);
        draw_keycap(x, "长按●", "返回", DY_COL_PR_KEY);
    } else if (s_ui.edit) {
        x = draw_keycap(x, "↻", "改值", DY_COL_BORDER);
        x = draw_keycap(x, "●", "确认", DY_COL_PR_KEY);
        draw_keycap(x, "■", "退出", DY_COL_RED_KEY);
    } else {
        x = draw_keycap(x, "↻", "选择", DY_COL_BORDER);
        x = draw_keycap(x, "●", "编辑", DY_COL_PR_KEY);
        if (s_ui.scr != DY_SCR_SET && s_ui.scr != DY_SCR_LEARN) {
            x = draw_keycap(x, "▶", "运行", DY_COL_GREEN_KEY);
        }
        draw_keycap(x, "长按●", "返回", DY_COL_PR_KEY);
    }
}

static void draw_home(void)
{
    int16_t pv_c = dy_ctrl_pv_c();
    const dy_auto_cfg_t *a = &g_dy.cfg.auto_cfg;
    dy_learn_stats_t st;
    int16_t est_hrc = 0, hmin = 0, hmax = 0;
    char lbuf[36];
    char rbuf[24];
    uint8_t i;

    dy_gfx_fill_rect(0, 32, (int16_t)DY_LCD_W, 258, DY_COL_BG);
    dy_gfx_fill_rect(185, 32, 1, 258, DY_COL_BORDER);

    dy_gfx_draw_ring_gauge(18, 36, pv_c, 0, g_dy.tc1_fault, 0U, DY_COL_BG);

    {
        const char *wt = (pv_c > 60) ? "炉膛余温 注意烫伤" : "炉膛已冷却";
        uint16_t wbg   = (pv_c > 60) ? DY_COL_YELLOW_DK : DY_COL_GREEN_DK;
        uint16_t wfg   = (pv_c > 60) ? DY_COL_YELLOW : DY_COL_GREEN;
        uint16_t ww    = (uint16_t)(dy_gfx_measure_text(wt, &dy_font_12) + 16U);
        int16_t wx     = (int16_t)(93 - (int16_t)(ww >> 1));
        dy_gfx_fill_round_rect(wx, 191, (int16_t)ww, 20, 9, wbg, wbg, DY_COL_BG);
        dy_gfx_draw_text_center(93, 193, wt, &dy_font_12, wfg, wbg);
    }

    /* Bottom-left expected hardness range & error card */
    dy_gfx_fill_round_rect(8, 216, 170, 67, 6, DY_COL_CARD, DY_COL_BORDER, DY_COL_BG);
    if (a->proc_type == DY_PROC_ANNEAL) {
        dy_gfx_draw_text(15, 221, DY_MATS[safe_mat_idx(a->mat_idx)].name, &dy_font_12, DY_COL_CYAN, DY_COL_CARD);
        dy_gfx_draw_text_right(171, 221, "退火", &dy_font_12, DY_COL_AMBER, DY_COL_CARD);
        snprintf(lbuf, sizeof(lbuf), "%d→%d℃", (int)a->anneal_c, (int)a->anneal_cool_c);
        dy_gfx_draw_text(15, 238, lbuf, &dy_font_16, DY_COL_TEXT, DY_COL_CARD);
        snprintf(lbuf, sizeof(lbuf), "%s · 随炉缓冷",
                 dy_mat_anneal_type_name(a->anneal_mode));
        dy_gfx_draw_text(15, 261, lbuf, &dy_font_12, DY_COL_SUBTEXT, DY_COL_CARD);
    } else {
        dy_ctrl_get_est_hrc_range(a, &est_hrc, &hmin, &hmax, &st);
        dy_gfx_draw_text(15, 221, DY_MATS[safe_mat_idx(a->mat_idx)].name, &dy_font_12, DY_COL_CYAN, DY_COL_CARD);
        if (st.sample_cnt > 0U && g_dy.cfg.learn_en) {
            snprintf(rbuf, sizeof(rbuf), "%u/%u次", (unsigned)st.sample_cnt, (unsigned)st.win_n);
            dy_gfx_draw_text_right(171, 221, rbuf, &dy_font_12, DY_COL_GREEN, DY_COL_CARD);
            snprintf(lbuf, sizeof(lbuf), "预计 %d~%d HRC", (int)hmin, (int)hmax);
            dy_gfx_draw_text(15, 238, lbuf, &dy_font_16, DY_COL_AMBER, DY_COL_CARD);
            fmt_signed_x10(rbuf, sizeof(rbuf), st.avg_err_x10);
            snprintf(lbuf, sizeof(lbuf), "偏%s 误差±%u", rbuf, (unsigned)st.spread_hrc);
            dy_gfx_draw_text(15, 261, lbuf, &dy_font_12, DY_COL_SUBTEXT, DY_COL_CARD);
        } else {
            dy_gfx_draw_text_right(171, 221, g_dy.cfg.learn_en ? "未学习" : "停用学习",
                                   &dy_font_12, DY_COL_MUTED, DY_COL_CARD);
            snprintf(lbuf, sizeof(lbuf), "预计 %d~%d HRC", (int)hmin, (int)hmax);
            dy_gfx_draw_text(15, 238, lbuf, &dy_font_16, DY_COL_TEXT, DY_COL_CARD);
            snprintf(lbuf, sizeof(lbuf), "参考误差 ±3 HRC");
            dy_gfx_draw_text(15, 261, lbuf, &dy_font_12, DY_COL_MUTED, DY_COL_CARD);
        }
    }

    for (i = 0U; i < 3U; i++) {
        int16_t ty = (int16_t)(44 + i * 82);
        uint8_t sel = (i == s_ui.cur) ? 1U : 0U;
        uint16_t fill = sel ? DY_COL_CYAN_DARK : DY_COL_PANEL;
        uint16_t bd   = sel ? DY_COL_CYAN : DY_COL_BORDER;

        dy_gfx_fill_round_rect(196, ty, 274, 74, 8, fill, bd, DY_COL_BG);
        dy_gfx_draw_tile_icon(210, (int16_t)(ty + 23), i, fill);
        dy_gfx_draw_text(252, (int16_t)(ty + 17), s_rows[i].label, &dy_font_16, DY_COL_TEXT, fill);
        dy_gfx_draw_text(252, (int16_t)(ty + 42), TILE_SUBS[i], &dy_font_12, DY_COL_MUTED, fill);
    }
}

static void format_row_value(const menu_row_t *r, char *val_buf, size_t vlen,
                             char *unit_buf, size_t ulen)
{
    val_buf[0]  = '\0';
    unit_buf[0] = '\0';

    if (r->kind == ROW_NAV) {
        if (r->nav_val) {
            snprintf(val_buf, vlen, "%s", r->nav_val);
        } else if (r->id == ACT_SELECT_CAT) {
            /* Filled per index below */
        }
        snprintf(unit_buf, ulen, "›");
    } else if (r->kind == ROW_OPT && r->val_u8 && r->opts) {
        uint8_t idx = *r->val_u8;
        if (idx >= r->opt_cnt) { idx = 0U; }
        snprintf(val_buf, vlen, "%s", r->opts[idx]);
    } else if (r->kind == ROW_NUM) {
        int32_t v = 0;
        if (r->val_i16) { v = *r->val_i16; }
        else if (r->val_u16) { v = *r->val_u16; }
        else if (r->val_u8) { v = *r->val_u8; }
        else if (r->val_i8) { v = *r->val_i8; }

        if (r->id == 1U && v == 0) {
            snprintf(val_buf, vlen, "最快");
        } else if (r->id == 4U && v == 0) {
            snprintf(val_buf, vlen, "自然");
        } else if (r->id == 3U && v == 0) {
            snprintf(val_buf, vlen, "关");
        } else if (r->id == 2U) {
            snprintf(val_buf, vlen, "%d.%d", (int)(v / 10), (int)(v % 10));
            if (r->unit) { snprintf(unit_buf, ulen, "%s", r->unit); }
        } else {
            snprintf(val_buf, vlen, "%d", (int)v);
            if (r->unit) { snprintf(unit_buf, ulen, "%s", r->unit); }
        }
    }
}

static void draw_menu_list(int16_t w)
{
    uint8_t j;
    int16_t list_w = (s_row_cnt > VISIBLE_ROWS) ? (int16_t)(w - 16) : (int16_t)(w - 10);

    for (j = 0U; j < VISIBLE_ROWS; j++) {
        uint8_t idx = (uint8_t)(s_ui.off + j);
        int16_t ry  = (int16_t)(40 + j * 33);
        const menu_row_t *r;
        uint8_t sel, ed;

        if (idx >= s_row_cnt) {
            break;
        }
        r   = &s_rows[idx];
        sel = (idx == s_ui.cur) ? 1U : 0U;
        ed  = (sel && s_ui.edit) ? 1U : 0U;

        if (r->kind == ROW_ACT) {
            uint16_t fill = r->is_back ? (sel ? DY_COL_BORDER_LT : DY_COL_PANEL)
                                       : (sel ? DY_COL_CYAN : DY_COL_CYAN_BTN);
            uint16_t bd   = r->is_back ? (sel ? DY_COL_CYAN : DY_COL_BORDER_LT)
                                       : (sel ? DY_COL_CYAN : DY_COL_CYAN_BD);
            uint16_t fg   = r->is_back ? (sel ? DY_COL_TEXT : DY_COL_SUBTEXT)
                                       : (sel ? DY_COL_DARK_TEXT : DY_COL_CYAN);
            dy_gfx_fill_round_rect(8, ry + 1, list_w, 30, 6, fill, bd, DY_COL_BG);
            dy_gfx_draw_text_center((int16_t)(8 + (list_w >> 1)), (int16_t)(ry + 8),
                                    r->label, &dy_font_16, fg, fill);
        } else {
            uint16_t rbg = sel ? DY_COL_SEL_BG : DY_COL_BG;
            uint16_t fbg = ed ? DY_COL_ED_BG : DY_COL_INPUT;
            uint16_t fbd = ed ? DY_COL_AMBER : (sel ? DY_COL_CYAN : DY_COL_BORDER);
            int16_t  fw  = 112;
            int16_t  fx  = (int16_t)(8 + list_w - fw - 4);
            char     vbuf[20];
            char     ubuf[16];

            if (sel) {
                dy_gfx_fill_round_rect(8, ry + 1, list_w, 31, 6, rbg, rbg, DY_COL_BG);
            }
            dy_gfx_draw_text(14, (int16_t)(ry + 8), r->label, &dy_font_16,
                             sel ? DY_COL_TEXT : DY_COL_SUBTEXT, rbg);

            format_row_value(r, vbuf, sizeof(vbuf), ubuf, sizeof(ubuf));
            if (r->kind == ROW_NAV && r->id == ACT_SELECT_CAT) {
                snprintf(vbuf, sizeof(vbuf), "%u种", (unsigned)DY_CATS[safe_cat_idx(idx)].mat_count);
            } else if (r->kind == ROW_NAV && r->id == ACT_SELECT_MAT) {
                uint8_t mi = safe_mat_idx((uint8_t)(DY_CATS[safe_cat_idx(s_ui.cat)].first_mat + idx));
                snprintf(vbuf, sizeof(vbuf), "%d℃", (int)DY_MATS[mi].quench_c);
            } else if (r->kind == ROW_NAV && r->id == ACT_GOTO_LEARN) {
                dy_learn_stats_t st;
                dy_geom_t g;
                dy_calc_geom(&g_dy.cfg.auto_cfg, &g);
                dy_learn_eval(g_dy.cfg.auto_cfg.mat_idx, g.d_mm, g_dy.cfg.learn_win, &st);
                if (st.sample_cnt > 0U) {
                    snprintf(vbuf, sizeof(vbuf), "%u/%u次",
                             (unsigned)st.sample_cnt, (unsigned)st.win_n);
                } else {
                    snprintf(vbuf, sizeof(vbuf), "去录入");
                }
            }

            dy_gfx_fill_round_rect(fx, (int16_t)(ry + 3), fw, 26, 5, fbg, fbd, rbg);
            if (ed) {
                dy_gfx_draw_text((int16_t)(fx + 6), (int16_t)(ry + 10), "◀",
                                 &dy_font_12, DY_COL_AMBER, fbg);
                dy_gfx_draw_text_right((int16_t)(fx + fw - 6), (int16_t)(ry + 10), "▶",
                                       &dy_font_12, DY_COL_AMBER, fbg);
            }
            {
                char combined[36];
                if (ubuf[0] && r->kind != ROW_NAV) {
                    snprintf(combined, sizeof(combined), "%s %s", vbuf, ubuf);
                } else {
                    snprintf(combined, sizeof(combined), "%s", vbuf);
                }
                dy_gfx_draw_text_center((int16_t)(fx + (fw >> 1)), (int16_t)(ry + 8),
                                        combined, &dy_font_16, DY_COL_TEXT, fbg);
                if (r->kind == ROW_NAV) {
                    dy_gfx_draw_text_right((int16_t)(fx + fw - 7), (int16_t)(ry + 9),
                                           "›", &dy_font_12, DY_COL_MUTED, fbg);
                }
            }
        }
    }

    if (s_row_cnt > VISIBLE_ROWS) {
        int16_t sbx = (int16_t)(w - 6);
        int16_t sbh = 230;
        int16_t th  = (int16_t)((sbh * VISIBLE_ROWS) / s_row_cnt);
        int16_t ty  = (int16_t)(40 + (sbh * s_ui.off) / s_row_cnt);
        dy_gfx_fill_rect(sbx, 40, 3, sbh, DY_COL_PANEL);
        dy_gfx_fill_rect(sbx, ty, 3, th, DY_COL_CYAN);
    }
}

static void draw_kv(int16_t x, int16_t y, int16_t w, const char *k, const char *v,
                    uint16_t vcol, uint16_t bg)
{
    dy_gfx_draw_text(x, y, k, &dy_font_12, DY_COL_MUTED, bg);
    dy_gfx_draw_text_right((int16_t)(x + w), y, v, &dy_font_12, vcol, bg);
}

static void draw_mat_panel(uint8_t mat_idx)
{
    const dy_material_t *m = &DY_MATS[safe_mat_idx(mat_idx)];
    int16_t curve[DY_TEMPER_PTS];
    int16_t xs[DY_TEMPER_PTS];
    dy_learn_stats_t st;
    char title[64];
    char buf[36];
    char sbuf[16];
    uint8_t i;
    int16_t px = 266;
    int16_t pw = 214;

    dy_gfx_fill_rect(px, 32, pw, 258, DY_COL_PANEL_SUB);
    dy_gfx_fill_rect(px, 32, 1, 258, DY_COL_BORDER);

    snprintf(title, sizeof(title), "%s · %s", m->name, DY_CATS[m->cat_idx].name);
    dy_gfx_draw_text(px + 10, 40, title, &dy_font_12, DY_COL_MUTED, DY_COL_PANEL_SUB);

    dy_mat_get_curve(mat_idx, curve);
    for (i = 0U; i < DY_TEMPER_PTS; i++) {
        xs[i] = (int16_t)(DY_TEMPER_TEMPS[i] - 150);
    }
    dy_gfx_draw_preview_curve(px + 10, 60, pw - 20, 52, xs, curve, DY_TEMPER_PTS,
                              500, 70, DY_COL_AMBER, 0U, DY_COL_PANEL_SUB);

    dy_gfx_draw_text(px + 10, 116, "150℃", &dy_font_12, DY_COL_MUTED, DY_COL_PANEL_SUB);
    dy_gfx_draw_text_center(px + pw / 2, 116, "回火曲线(HRC)", &dy_font_12, DY_COL_MUTED, DY_COL_PANEL_SUB);
    dy_gfx_draw_text_right(px + pw - 10, 116, "650℃", &dy_font_12, DY_COL_MUTED, DY_COL_PANEL_SUB);

    snprintf(buf, sizeof(buf), "%d℃ (%s)", (int)m->quench_c, m->medium);
    draw_kv(px + 10, 140, pw - 20, "淬火参数", buf, DY_COL_TEXT, DY_COL_PANEL_SUB);
    snprintf(buf, sizeof(buf), "HRC %d", (int)dy_mat_quench_hrc(mat_idx));
    draw_kv(px + 10, 160, pw - 20, "淬火硬度", buf, DY_COL_TEXT, DY_COL_PANEL_SUB);
    snprintf(buf, sizeof(buf), "%d℃", (int)m->def_temper_c);
    draw_kv(px + 10, 180, pw - 20, "推荐回火", buf, DY_COL_TEXT, DY_COL_PANEL_SUB);
    snprintf(buf, sizeof(buf), "%d℃ %s", (int)dy_mat_anneal_c(mat_idx),
             dy_mat_anneal_type_name(dy_mat_anneal_type(mat_idx)));
    draw_kv(px + 10, 200, pw - 20, "推荐退火", buf, DY_COL_CYAN, DY_COL_PANEL_SUB);
    draw_kv(px + 10, 220, pw - 20, "用途", m->usage, DY_COL_TEXT, DY_COL_PANEL_SUB);

    dy_learn_eval(mat_idx, 0U, g_dy.cfg.learn_win, &st);
    if (st.sample_cnt > 0U) {
        fmt_signed_x10(sbuf, sizeof(sbuf), st.avg_err_x10);
        snprintf(buf, sizeof(buf), "%s ±%u (%u次)", sbuf,
                 (unsigned)st.spread_hrc, (unsigned)st.sample_cnt);
        draw_kv(px + 10, 240, pw - 20, "学习修正", buf, DY_COL_GREEN, DY_COL_PANEL_SUB);
    } else {
        draw_kv(px + 10, 240, pw - 20, "学习修正", "未学习", DY_COL_MUTED, DY_COL_PANEL_SUB);
    }
}

static void draw_cat_panel(void)
{
    int16_t px = 266;
    int16_t pw = 214;
    uint8_t ci = (s_ui.cur < DY_CAT_COUNT) ? s_ui.cur : 0U;
    uint8_t first = DY_CATS[ci].first_mat;
    uint8_t cnt   = DY_CATS[ci].mat_count;
    char hdr[64];
    int16_t cx = px + 10;
    int16_t cy = 66;
    uint8_t i;

    dy_gfx_fill_rect(px, 32, pw, 258, DY_COL_PANEL_SUB);
    dy_gfx_fill_rect(px, 32, 1, 258, DY_COL_BORDER);

    if (s_ui.cur >= DY_CAT_COUNT) {
        return;
    }
    snprintf(hdr, sizeof(hdr), "%s · %u种", DY_CATS[ci].name, (unsigned)cnt);
    dy_gfx_draw_text(px + 10, 42, hdr, &dy_font_12, DY_COL_MUTED, DY_COL_PANEL_SUB);

    for (i = 0U; i < cnt; i++) {
        const char *nm = DY_MATS[first + i].name;
        uint16_t tw = dy_gfx_measure_text(nm, &dy_font_12);
        if (cx + (int16_t)tw > px + pw - 10) {
            cx = px + 10;
            cy = (int16_t)(cy + 22);
            if (cy > 228) {
                break;
            }
        }
        dy_gfx_draw_text(cx, cy, nm, &dy_font_12, DY_COL_SUBTEXT, DY_COL_PANEL_SUB);
        cx = (int16_t)(cx + (int16_t)tw + 12);
    }

    draw_kv(px + 10, 254, pw - 20, "当前材料",
            DY_MATS[safe_mat_idx(g_dy.cfg.auto_cfg.mat_idx)].name, DY_COL_CYAN, DY_COL_PANEL_SUB);
}

static void draw_learn_panel(void)
{
    uint8_t mi = (s_ui.learn_mat < DY_MAT_COUNT) ? s_ui.learn_mat : 0U;
    dy_learn_stats_t st;
    dy_learn_sample_t rec[5];
    uint8_t rcnt;
    uint8_t k;
    int16_t px = 276;
    int16_t pw = 204;
    int16_t est, hmin, hmax;
    char buf[44];
    char sbuf[16];

    dy_gfx_fill_rect(px, 32, pw, 258, DY_COL_PANEL_SUB);
    dy_gfx_fill_rect(px, 32, 1, 258, DY_COL_BORDER);

    dy_learn_eval(mi, s_ui.learn_d_mm, g_dy.cfg.learn_win, &st);
    {
        uint8_t use_learn = (g_dy.cfg.learn_en && st.sample_cnt > 0U) ? 1U : 0U;
        int8_t corr = use_learn ? st.corr_hrc : g_dy.cfg.hrc_corr;
        uint8_t spr = use_learn ? st.spread_hrc : 3U;
        est = (int16_t)(s_ui.learn_base_pred + corr);
        if (est < 12) { est = 12; }
        if (est > 70) { est = 70; }
        hmin = (int16_t)(est - (int16_t)spr);
        hmax = (int16_t)(est + (int16_t)spr);
        if (hmin < 12) { hmin = 12; }
        if (hmax > 70) { hmax = 70; }
        st.spread_hrc = spr;
    }

    snprintf(buf, sizeof(buf), "%s · 学习 %u/%u次",
             DY_MATS[mi].name, (unsigned)st.sample_cnt, (unsigned)st.win_n);
    dy_gfx_draw_text(px + 10, 38, buf, &dy_font_12, DY_COL_CYAN, DY_COL_PANEL_SUB);

    if (s_ui.learn_proc == DY_PROC_QUENCH_ONLY) {
        snprintf(buf, sizeof(buf), "%dHRC(仅淬火)", (int)s_ui.learn_base_pred);
    } else {
        snprintf(buf, sizeof(buf), "%dHRC(%d℃)", (int)s_ui.learn_base_pred, (int)s_ui.learn_temper_c);
    }
    draw_kv(px + 10, 58, pw - 20, "理论基准", buf, DY_COL_TEXT, DY_COL_PANEL_SUB);

    if (st.sample_cnt > 0U) {
        snprintf(buf, sizeof(buf), "%d.%d HRC",
                 (int)(st.avg_actual_x10 / 10), (int)(st.avg_actual_x10 % 10));
        draw_kv(px + 10, 76, pw - 20, "平均实测", buf, DY_COL_AMBER, DY_COL_PANEL_SUB);

        fmt_signed_x10(sbuf, sizeof(sbuf), st.avg_err_x10);
        snprintf(buf, sizeof(buf), "%s (取%+d)", sbuf, (int)st.corr_hrc);
        draw_kv(px + 10, 94, pw - 20, "加权偏差", buf, DY_COL_GREEN, DY_COL_PANEL_SUB);
    } else {
        draw_kv(px + 10, 76, pw - 20, "平均实测", "--", DY_COL_MUTED, DY_COL_PANEL_SUB);
        draw_kv(px + 10, 94, pw - 20, "加权偏差", "0 (未学习)", DY_COL_MUTED, DY_COL_PANEL_SUB);
    }

    snprintf(buf, sizeof(buf), "%d~%d (±%u)", (int)hmin, (int)hmax, (unsigned)st.spread_hrc);
    draw_kv(px + 10, 112, pw - 20, "预计范围", buf,
            (st.sample_cnt > 0U) ? DY_COL_GREEN : DY_COL_TEXT, DY_COL_PANEL_SUB);

    dy_gfx_fill_rect(px + 10, 134, pw - 20, 1, DY_COL_BORDER);
    dy_gfx_draw_text(px + 10, 140, "最近记录 (厚/实测/差)", &dy_font_12, DY_COL_MUTED, DY_COL_PANEL_SUB);

    rcnt = dy_learn_get_recent(mi, rec, 5U);
    if (rcnt == 0U) {
        dy_gfx_draw_text(px + 10, 166, "暂无实测记录", &dy_font_12, DY_COL_MUTED, DY_COL_PANEL_SUB);
    } else {
        for (k = 0U; k < rcnt; k++) {
            int16_t ry = (int16_t)(160 + k * 19);
            snprintf(buf, sizeof(buf), "#%u  %umm", (unsigned)(k + 1U), (unsigned)rec[k].d_mm);
            dy_gfx_draw_text(px + 10, ry, buf, &dy_font_12, DY_COL_SUBTEXT, DY_COL_PANEL_SUB);
            snprintf(buf, sizeof(buf), "%uHRC (%+d)",
                     (unsigned)rec[k].actual_hrc, (int)rec[k].err_hrc);
            dy_gfx_draw_text_right(px + pw - 10, ry, buf, &dy_font_12,
                                   (rec[k].err_hrc == 0) ? DY_COL_GREEN : DY_COL_AMBER,
                                   DY_COL_PANEL_SUB);
        }
    }

    snprintf(buf, sizeof(buf), "每满%u次循环覆盖旧样本", (unsigned)st.win_n);
    dy_gfx_draw_text(px + 10, 266, buf, &dy_font_12, DY_COL_MUTED, DY_COL_PANEL_SUB);
}

static void draw_summary_panel(void)
{
    uint8_t is_auto = (s_ui.scr == DY_SCR_AUTO) ? 1U : 0U;
    dy_proc_params_t pr;
    dy_learn_stats_t st;
    int16_t est_hrc = 0, hmin = 0, hmax = 0;
    int16_t px = 298;
    int16_t pw = 182;
    int16_t xs[10];
    int16_t ys[10];
    uint8_t npts = 0U;
    int16_t t = 0;
    int16_t from_c = 25;
    int16_t r;
    char buf[40];
    uint16_t tot_m;

    memset(&st, 0, sizeof(st));
    st.spread_hrc = 3U;
    if (is_auto) {
        dy_ctrl_calc_auto(&g_dy.cfg.auto_cfg, &pr, &st);
        if (pr.proc_type != DY_PROC_ANNEAL) {
            dy_ctrl_get_est_hrc_range(&g_dy.cfg.auto_cfg, &est_hrc, &hmin, &hmax, NULL);
        }
    } else {
        dy_calc_manual_process(&g_dy.cfg.manual_cfg, &pr);
    }

    dy_gfx_fill_rect(px, 32, pw, 258, DY_COL_PANEL_SUB);
    dy_gfx_fill_rect(px, 32, 1, 258, DY_COL_BORDER);

    dy_gfx_draw_text(px + 10, 40, is_auto ? "自动计算 · 工艺预览" : "工艺预览",
                     &dy_font_12, DY_COL_MUTED, DY_COL_PANEL_SUB);

    r = (pr.rate_c_min > 0U) ? (int16_t)pr.rate_c_min : 12;
    xs[npts] = 0; ys[npts] = 25; npts++;
    if (pr.preheat) {
        if (pr.preheat_c > from_c) { t = (int16_t)(t + (pr.preheat_c - from_c) / r); }
        xs[npts] = t; ys[npts] = pr.preheat_c; npts++;
        t = (int16_t)(t + (int16_t)pr.preheat_min);
        xs[npts] = t; ys[npts] = pr.preheat_c; npts++;
        from_c = pr.preheat_c;
    }
    if (pr.quench_c > from_c) { t = (int16_t)(t + (pr.quench_c - from_c) / r); }
    xs[npts] = t; ys[npts] = pr.quench_c; npts++;
    t = (int16_t)(t + (int16_t)pr.quench_min);
    xs[npts] = t; ys[npts] = pr.quench_c; npts++;
    if (pr.proc_type == DY_PROC_ANNEAL) {
        int16_t cool_from = pr.quench_c;
        uint16_t cm;
        if (pr.anneal_type == DY_ANN_ISO && pr.iso_min > 0U) {
            t = (int16_t)(t + (int16_t)dy_est_cool_min(pr.quench_c, pr.iso_c));
            xs[npts] = t; ys[npts] = pr.iso_c; npts++;
            t = (int16_t)(t + (int16_t)pr.iso_min);
            xs[npts] = t; ys[npts] = pr.iso_c; npts++;
            cool_from = pr.iso_c;
        }
        cm = dy_est_cool_min(cool_from, pr.temper_c);
        if (pr.cool_rate_c_h > 0U && cool_from > pr.temper_c) {
            uint16_t rm = (uint16_t)(((uint32_t)(cool_from - pr.temper_c) * 60UL +
                                      (uint32_t)pr.cool_rate_c_h - 1UL) /
                                     (uint32_t)pr.cool_rate_c_h);
            if (rm > cm) { cm = rm; }
        }
        t = (int16_t)(t + (int16_t)cm);
        xs[npts] = t; ys[npts] = pr.temper_c; npts++;
    } else if (pr.do_temper) {
        t = (int16_t)(t + (int16_t)dy_est_cool_min(pr.quench_c, pr.temper_c));
        xs[npts] = t; ys[npts] = pr.temper_c; npts++;
        t = (int16_t)(t + (int16_t)pr.temper_min);
        xs[npts] = t; ys[npts] = pr.temper_c; npts++;
    }
    dy_gfx_draw_preview_curve(px + 10, 58, pw - 20, 54, xs, ys, npts,
                              (t > 0) ? t : 1, 1100, DY_COL_CYAN, 1U, DY_COL_PANEL_SUB);

    {
        int16_t ky = 122;
        if (is_auto) {
            uint32_t wg = pr.geom.weight_g;
            if (wg < 10000UL) {
                snprintf(buf, sizeof(buf), "%umm / %lu.%02lukg",
                         (unsigned)pr.geom.d_mm, (unsigned long)(wg / 1000UL),
                         (unsigned long)((wg % 1000UL) / 10UL));
            } else {
                snprintf(buf, sizeof(buf), "%umm / %lu.%01lukg",
                         (unsigned)pr.geom.d_mm, (unsigned long)(wg / 1000UL),
                         (unsigned long)((wg % 1000UL) / 100UL));
            }
            draw_kv(px + 10, ky, pw - 20, "厚度/重量", buf, DY_COL_TEXT, DY_COL_PANEL_SUB);
            ky = (int16_t)(ky + 22);
        }

        snprintf(buf, sizeof(buf), "%d℃×%u分", (int)pr.quench_c, (unsigned)pr.quench_min);
        draw_kv(px + 10, ky, pw - 20, (pr.proc_type == DY_PROC_ANNEAL) ? "退火" : "淬火",
                buf, DY_COL_TEXT, DY_COL_PANEL_SUB);
        ky = (int16_t)(ky + 22);

        if (pr.anneal_type == DY_ANN_ISO && pr.proc_type == DY_PROC_ANNEAL && pr.iso_min > 0U) {
            snprintf(buf, sizeof(buf), "%d℃×%u分", (int)pr.iso_c, (unsigned)pr.iso_min);
            draw_kv(px + 10, ky, pw - 20, "等温", buf, DY_COL_TEXT, DY_COL_PANEL_SUB);
            ky = (int16_t)(ky + 22);
        } else {
            if (pr.preheat) {
                snprintf(buf, sizeof(buf), "%d℃×%u分", (int)pr.preheat_c, (unsigned)pr.preheat_min);
            } else {
                snprintf(buf, sizeof(buf), "无");
            }
            draw_kv(px + 10, ky, pw - 20, "预热", buf, DY_COL_TEXT, DY_COL_PANEL_SUB);
            ky = (int16_t)(ky + 22);
        }

        if (pr.proc_type == DY_PROC_ANNEAL) {
            snprintf(buf, sizeof(buf), "冷至%d℃", (int)pr.temper_c);
            draw_kv(px + 10, ky, pw - 20, "随炉缓冷", buf, DY_COL_TEXT, DY_COL_PANEL_SUB);
            ky = (int16_t)(ky + 22);
            draw_kv(px + 10, ky, pw - 20, "退火方式",
                    dy_mat_anneal_type_name(pr.anneal_type), DY_COL_CYAN, DY_COL_PANEL_SUB);
            ky = (int16_t)(ky + 24);
        } else {
            if (pr.do_temper) {
                snprintf(buf, sizeof(buf), "%d℃×%u分", (int)pr.temper_c, (unsigned)pr.temper_min);
            } else {
                snprintf(buf, sizeof(buf), "无");
            }
            draw_kv(px + 10, ky, pw - 20, (pr.proc_type == DY_PROC_QT) ? "调质" : "回火",
                    buf, DY_COL_TEXT, DY_COL_PANEL_SUB);
            ky = (int16_t)(ky + 22);

            if (is_auto) {
                uint8_t learned = (st.sample_cnt > 0U && g_dy.cfg.learn_en) ? 1U : 0U;
                snprintf(buf, sizeof(buf), "%d~%d (±%u)",
                         (int)hmin, (int)hmax, (unsigned)(learned ? st.spread_hrc : 3U));
                draw_kv(px + 10, ky, pw - 20, "预计硬度", buf,
                        learned ? DY_COL_GREEN : DY_COL_TEXT, DY_COL_PANEL_SUB);
                ky = (int16_t)(ky + 24);
            } else {
                ky = (int16_t)(ky + 10);
            }
        }

        dy_gfx_fill_rect(px + 10, ky, pw - 20, 1, DY_COL_BORDER);
        tot_m = dy_est_total_min(&pr);
        snprintf(buf, sizeof(buf), "%u时%02u分", (unsigned)(tot_m / 60U), (unsigned)(tot_m % 60U));
        dy_gfx_draw_text(px + 10, ky + 8, "预计总时长", &dy_font_12, DY_COL_MUTED, DY_COL_PANEL_SUB);
        dy_gfx_draw_text_right(px + pw - 10, ky + 6, buf, &dy_font_16, DY_COL_AMBER, DY_COL_PANEL_SUB);
    }
}

static void draw_run_screen(void)
{
    int16_t pv_c = dy_ctrl_pv_c();
    int16_t sp_c = dy_ctrl_sp_c();
    uint8_t cur_i;
    const dy_step_t *st;
    char buf[48];
    char tl[24];
    uint8_t k;

    if (g_dy.step_count == 0U) {
        return;
    }
    cur_i = (g_dy.step_idx < g_dy.step_count) ? g_dy.step_idx : (uint8_t)(g_dy.step_count - 1U);
    st = &g_dy.steps[cur_i];

    dy_gfx_fill_rect(0, 32, (int16_t)DY_LCD_W, 258, DY_COL_BG);
    dy_gfx_fill_rect(185, 32, 1, 258, DY_COL_BORDER);

    /* Left gauge + cards */
    dy_gfx_draw_ring_gauge(18, 36, pv_c, sp_c, g_dy.tc1_fault, 1U, DY_COL_BG);

    /* Setpoint card */
    dy_gfx_fill_round_rect(8, 194, 82, 86, 6, DY_COL_CARD, DY_COL_CARD, DY_COL_BG);
    dy_gfx_draw_text(16, 200, "设定", &dy_font_12, DY_COL_MUTED, DY_COL_CARD);
    snprintf(buf, sizeof(buf), "%d", (int)sp_c);
    dy_gfx_draw_text(16, 222, buf, &dy_font_16, DY_COL_AMBER, DY_COL_CARD);
    dy_gfx_draw_text(62, 224, "℃", &dy_font_12, DY_COL_MUTED, DY_COL_CARD);

    /* Power card */
    dy_gfx_fill_round_rect(96, 194, 82, 86, 6, DY_COL_CARD, DY_COL_CARD, DY_COL_BG);
    dy_gfx_draw_text(104, 200, "功率", &dy_font_12, DY_COL_MUTED, DY_COL_CARD);
    snprintf(buf, sizeof(buf), "%u%%", (unsigned)((g_dy.out_permille + 5U) / 10U));
    dy_gfx_draw_text(104, 220, buf, &dy_font_16, DY_COL_ORANGE, DY_COL_CARD);
    dy_gfx_fill_round_rect(104, 244, 66, 6, 3, DY_COL_TRACK, DY_COL_TRACK, DY_COL_CARD);
    {
        int16_t pw_w = (int16_t)((66UL * g_dy.out_permille) / 1000UL);
        if (pw_w > 0) {
            dy_gfx_fill_round_rect(104, 244, pw_w, 6, 3, DY_COL_ORANGE, DY_COL_ORANGE, DY_COL_TRACK);
        }
    }
    snprintf(buf, sizeof(buf), "%u.%ukW %u.%uA",
             (unsigned)(g_dy.power_w / 1000U), (unsigned)((g_dy.power_w % 1000U) / 100U),
             (unsigned)(g_dy.curr_da / 10U), (unsigned)(g_dy.curr_da % 10U));
    dy_gfx_draw_text(101, 258, buf, &dy_font_12, DY_COL_MUTED, DY_COL_CARD);

    /* Right column header */
    {
        uint32_t el_m = g_dy.run_elapsed_s / 60UL;
        snprintf(buf, sizeof(buf), "步骤 %u/%u · 已用 %lu时%02lu分",
                 (unsigned)(cur_i + 1U), (unsigned)g_dy.step_count,
                 (unsigned long)(el_m / 60UL), (unsigned long)(el_m % 60UL));
        dy_gfx_draw_text(194, 38, buf, &dy_font_12, DY_COL_MUTED, DY_COL_BG);
        dy_gfx_draw_text(194, 54, st->name, &dy_font_16, DY_COL_TEXT, DY_COL_BG);
    }

    if (st->type == DY_STEP_PREHEAT_HOLD || st->type == DY_STEP_QUENCH_HOLD ||
        st->type == DY_STEP_TEMPER_HOLD) {
        int32_t diff = (int32_t)pv_c - (int32_t)sp_c;
        if (diff < 0) { diff = -diff; }
        if (g_dy.hold_elapsed_s == 0UL && diff > (int32_t)g_dy.cfg.band_c) {
            snprintf(tl, sizeof(tl), "等待到温");
            dy_gfx_draw_text_right(472, 50, tl, &dy_font_16, DY_COL_AMBER, DY_COL_BG);
        } else {
            uint32_t tgt_s = (uint32_t)st->hold_min * 60UL;
            uint32_t rem_s = (tgt_s > g_dy.hold_elapsed_s) ? (tgt_s - g_dy.hold_elapsed_s) : 0UL;
            snprintf(tl, sizeof(tl), "%lu:%02lu", (unsigned long)(rem_s / 60UL), (unsigned long)(rem_s % 60UL));
            dy_gfx_draw_text_right(472, 38, tl, &dy_font_num36, DY_COL_AMBER, DY_COL_BG);
        }
    } else if (st->type == DY_STEP_PREHEAT_RAMP || st->type == DY_STEP_QUENCH_RAMP) {
        dy_gfx_draw_text_right(472, 50, "升温中", &dy_font_16, DY_COL_AMBER, DY_COL_BG);
    } else if (st->type == DY_STEP_COOL) {
        dy_gfx_draw_text_right(472, 50, "炉冷中", &dy_font_16, DY_COL_AMBER, DY_COL_BG);
    } else {
        dy_gfx_draw_text_right(472, 50, "待确认", &dy_font_16, DY_COL_AMBER, DY_COL_BG);
    }

    /* Trend chart */
    dy_gfx_draw_run_chart(194, 80, 278, 170, g_dy.hist_pv, g_dy.hist_sp, g_dy.hist_count);

    /* Step progress chips */
    if (g_dy.step_count > 0U) {
        int16_t gap = 3;
        int16_t total_w = 278;
        int16_t cw = (int16_t)((total_w - (int16_t)(g_dy.step_count - 1U) * gap) / (int16_t)g_dy.step_count);
        for (k = 0U; k < g_dy.step_count; k++) {
            int16_t cx = (int16_t)(194 + k * (cw + gap));
            uint8_t is_dn = (k < g_dy.step_idx || g_dy.done) ? 1U : 0U;
            uint8_t is_cu = (!is_dn && k == g_dy.step_idx) ? 1U : 0U;
            uint16_t cbg  = is_cu ? DY_COL_CYAN_DARK : DY_COL_PANEL;
            uint16_t cfg  = is_dn ? DY_COL_GREEN : (is_cu ? DY_COL_TEXT : DY_COL_MUTED);
            uint16_t cbd  = is_dn ? DY_COL_GREEN : (is_cu ? DY_COL_CYAN : DY_COL_PANEL);

            dy_gfx_fill_round_rect(cx, 256, cw, 24, 3, cbg, cbg, DY_COL_BG);
            dy_gfx_fill_rect(cx, 278, cw, 2, cbd);
            dy_gfx_draw_text_center((int16_t)(cx + (cw >> 1)), 260, g_dy.steps[k].short_name,
                                    &dy_font_12, cfg, cbg);
        }
    }

    /* Door open banner */
    if (g_dy.door_open && !g_dy.done) {
        dy_gfx_fill_rect(186, 32, (int16_t)(DY_LCD_W - 186U), 20, DY_COL_YELLOW_DK);
        dy_gfx_draw_text_center(333, 35, "炉门打开 · 加热暂停", &dy_font_12,
                                DY_COL_YELLOW, DY_COL_YELLOW_DK);
    }

    /* Modals */
    if (g_dy.done) {
        dy_gfx_fill_round_rect(70, 92, 340, 128, 10, DY_COL_PANEL, DY_COL_BORDER_LT, DY_COL_BG);
        dy_gfx_fill_rect(71, 92, 338, 3, DY_COL_GREEN);
        if (g_dy.mode == DY_MODE_AUTO && g_dy.proc.proc_type == DY_PROC_ANNEAL) {
            dy_gfx_draw_text_center(240, 112, "✔ 退火完成", &dy_font_16, DY_COL_TEXT, DY_COL_PANEL);
            dy_gfx_draw_text_center(240, 144, "已缓冷至出炉温度，加热已关闭", &dy_font_16, DY_COL_SUBTEXT, DY_COL_PANEL);
            dy_gfx_draw_text_center(240, 178, "▶再次运行 · ●/■返回", &dy_font_12, DY_COL_CYAN, DY_COL_PANEL);
        } else if (g_dy.mode == DY_MODE_AUTO) {
            dy_gfx_draw_text_center(240, 112, "✔ 工艺完成", &dy_font_16, DY_COL_TEXT, DY_COL_PANEL);
            dy_gfx_draw_text_center(240, 144, "可以出炉，加热已关闭", &dy_font_16, DY_COL_SUBTEXT, DY_COL_PANEL);
            dy_gfx_draw_text_center(240, 178, "▶再次运行 · ●录硬度 · ■返回", &dy_font_12, DY_COL_CYAN, DY_COL_PANEL);
        } else {
            dy_gfx_draw_text_center(240, 112, "✔ 工艺完成", &dy_font_16, DY_COL_TEXT, DY_COL_PANEL);
            dy_gfx_draw_text_center(240, 144, "可以出炉，加热已关闭", &dy_font_16, DY_COL_SUBTEXT, DY_COL_PANEL);
            dy_gfx_draw_text_center(240, 178, "▶再次运行 · ●/■返回", &dy_font_12, DY_COL_CYAN, DY_COL_PANEL);
        }
    } else if (s_ui.pause_dlg) {
        uint16_t b0 = (s_ui.pause_sel == 0U) ? DY_COL_CYAN : DY_COL_FT_BG;
        uint16_t f0 = (s_ui.pause_sel == 0U) ? DY_COL_DARK_TEXT : DY_COL_SUBTEXT;
        uint16_t b1 = (s_ui.pause_sel == 1U) ? DY_COL_CYAN : DY_COL_FT_BG;
        uint16_t f1 = (s_ui.pause_sel == 1U) ? DY_COL_DARK_TEXT : DY_COL_SUBTEXT;

        dy_gfx_fill_round_rect(90, 88, 300, 140, 10, DY_COL_PANEL, DY_COL_BORDER_LT, DY_COL_BG);
        dy_gfx_fill_rect(91, 88, 298, 3, DY_COL_CYAN);
        dy_gfx_draw_text_center(240, 106, "已暂停加热", &dy_font_16, DY_COL_TEXT, DY_COL_PANEL);

        dy_gfx_fill_round_rect(114, 140, 252, 32, 6, b0, b0, DY_COL_PANEL);
        dy_gfx_draw_text_center(240, 148, "继续运行", &dy_font_16, f0, b0);

        dy_gfx_fill_round_rect(114, 180, 252, 32, 6, b1, b1, DY_COL_PANEL);
        dy_gfx_draw_text_center(240, 188, "终止工艺", &dy_font_16, f1, b1);
    } else if (g_dy.wait_confirm) {
        uint8_t blink = (uint8_t)(((dy_port_millis() / 500UL) & 1UL) == 0UL);
        dy_gfx_fill_round_rect(70, 82, 340, 150, 10, DY_COL_PANEL, DY_COL_BORDER_LT, DY_COL_BG);
        dy_gfx_fill_rect(71, 82, 338, 3, DY_COL_AMBER);
        dy_gfx_fill_circle(172, 112, 6, blink ? DY_COL_YELLOW : DY_COL_YELLOW_DK, DY_COL_PANEL);
        dy_gfx_draw_text_center(246, 104, st->name, &dy_font_16, DY_COL_TEXT, DY_COL_PANEL);
        if (st->type == DY_STEP_WAIT_QUENCH) {
            dy_gfx_draw_text_center(240, 138, "淬火保温完成，请出炉淬火冷却",
                                    &dy_font_16, DY_COL_SUBTEXT, DY_COL_PANEL);
            if (g_dy.proc.do_temper) {
                dy_gfx_draw_text_center(240, 164, "冷却后按启动，炉子降温到回火温度",
                                        &dy_font_12, DY_COL_MUTED, DY_COL_PANEL);
            }
        } else {
            dy_gfx_draw_text_center(240, 138, "已降到回火温度",
                                    &dy_font_16, DY_COL_SUBTEXT, DY_COL_PANEL);
            dy_gfx_draw_text_center(240, 164, "请装入已冷却的工件，开始回火",
                                    &dy_font_12, DY_COL_MUTED, DY_COL_PANEL);
        }
        dy_gfx_draw_text_center(240, 196, "按【启动】确认", &dy_font_16, DY_COL_YELLOW, DY_COL_PANEL);
    }
}

static void draw_repeat_modal(void)
{
    uint16_t b0 = (s_ui.repeat_sel == 0U) ? DY_COL_CYAN : DY_COL_FT_BG;
    uint16_t f0 = (s_ui.repeat_sel == 0U) ? DY_COL_DARK_TEXT : DY_COL_SUBTEXT;
    uint16_t b1 = (s_ui.repeat_sel == 1U) ? DY_COL_CYAN : DY_COL_FT_BG;
    uint16_t f1 = (s_ui.repeat_sel == 1U) ? DY_COL_DARK_TEXT : DY_COL_SUBTEXT;
    char info[64];

    dy_gfx_fill_round_rect(60, 68, 360, 178, 10, DY_COL_PANEL, DY_COL_BORDER_LT, DY_COL_BG);
    dy_gfx_fill_rect(61, 68, 358, 3, DY_COL_AMBER);
    dy_gfx_draw_text_center(240, 82, "再次启动确认", &dy_font_16, DY_COL_TEXT, DY_COL_PANEL);

    if (s_ui.repeat_mode == DY_MODE_MANUAL) {
        const dy_manual_cfg_t *m = &g_dy.cfg.manual_cfg;
        snprintf(info, sizeof(info), "手动 · %d℃×%u分%s",
                 (int)m->quench_c, (unsigned)m->quench_min,
                 m->do_temper ? " +回火" : "");
    } else {
        const dy_auto_cfg_t *a = &g_dy.cfg.auto_cfg;
        uint8_t mi = safe_mat_idx(a->mat_idx);
        if (a->proc_type == DY_PROC_ANNEAL) {
            snprintf(info, sizeof(info), "%s · %s %d℃",
                     DY_MATS[mi].name,
                     dy_mat_anneal_type_name(a->anneal_mode),
                     (int)a->anneal_c);
        } else {
            snprintf(info, sizeof(info), "%s · %s %d℃",
                     DY_MATS[mi].name,
                     OPT_PROCTYPE[(a->proc_type < 4U) ? a->proc_type : 0U],
                     (int)DY_MATS[mi].quench_c);
        }
    }
    dy_gfx_draw_text_center(240, 108, info, &dy_font_12, DY_COL_CYAN, DY_COL_PANEL);
    dy_gfx_draw_text_center(240, 128,
                            g_dy.door_open ? "炉门未关闭，请先关门" : "请确认已装入新工件并关闭炉门",
                            &dy_font_12,
                            g_dy.door_open ? DY_COL_RED_LIGHT : DY_COL_YELLOW,
                            DY_COL_PANEL);

    dy_gfx_fill_round_rect(88, 154, 304, 32, 6, b0, b0, DY_COL_PANEL);
    dy_gfx_draw_text_center(240, 162, "▶ 确认再次开始", &dy_font_16, f0, b0);

    dy_gfx_fill_round_rect(88, 194, 304, 32, 6, b1, b1, DY_COL_PANEL);
    dy_gfx_draw_text_center(240, 202, "取消", &dy_font_16, f1, b1);
}

static void draw_alarm_overlay(void)
{
    char code_str[24];
    char title_str[48];
    const char *desc = dy_ctrl_alarm_desc(g_dy.alarm);
    uint8_t still = dy_ctrl_alarm_still_active();

    dy_gfx_fill_rect(0, 32, (int16_t)DY_LCD_W, 258, DY_COL_RED_ALERT);
    dy_gfx_draw_rect(0, 32, (int16_t)DY_LCD_W, 258, DY_COL_RED);
    dy_gfx_draw_rect(1, 33, (int16_t)(DY_LCD_W - 2U), 256, DY_COL_RED);
    dy_gfx_draw_rect(2, 34, (int16_t)(DY_LCD_W - 4U), 254, DY_COL_RED);

    snprintf(code_str, sizeof(code_str), "报警代码 E%02u", (unsigned)g_dy.alarm);
    dy_gfx_draw_text_center(240, 74, code_str, &dy_font_12, DY_COL_RED_PINK, DY_COL_RED_ALERT);

    snprintf(title_str, sizeof(title_str), "⚠ %s", dy_ctrl_alarm_title(g_dy.alarm));
    dy_gfx_draw_text_center(240, 108, title_str, &dy_font_16, DY_COL_RED_LIGHT, DY_COL_RED_ALERT);

    dy_gfx_draw_text_center(240, 150, desc, &dy_font_12, DY_COL_TEXT, DY_COL_RED_ALERT);
    dy_gfx_draw_text_center(240, 188,
                            still ? "故障仍存在" : "故障已排除，按【停止】复位",
                            &dy_font_16, still ? DY_COL_RED_LIGHT : DY_COL_YELLOW,
                            DY_COL_RED_ALERT);
}

void dy_ui_render(uint8_t force_full)
{
    uint32_t now         = dy_port_millis();
    int16_t  pv_c        = dy_ctrl_pv_c();
    int16_t  sp_c        = dy_ctrl_sp_c();
    uint8_t  heat        = dy_ctrl_is_heating_active();
    uint8_t  alarm_still = (g_dy.alarm != DY_ALARM_NONE) ? dy_ctrl_alarm_still_active() : 0U;
    uint32_t el_min      = g_dy.run_elapsed_s / 60UL;
    uint8_t  toast_on    = (g_dy.toast_until_ms != 0UL && (int32_t)(g_dy.toast_until_ms - now) > 0) ? 1U : 0U;
    uint32_t blink_hs    = now / 500UL;

    if (force_full) {
        s_ui.dirty_full = 1U;
        s_ui.dirty_hdr  = 1U;
        s_ui.dirty_ft   = 1U;
    }

    if (g_dy.running != s_ui.last_running || g_dy.paused != s_ui.last_paused ||
        g_dy.wait_confirm != s_ui.last_wait || g_dy.done != s_ui.last_done ||
        g_dy.door_open != s_ui.last_door || heat != s_ui.last_heat ||
        g_dy.alarm != s_ui.last_alarm || alarm_still != s_ui.last_alarm_still ||
        g_dy.tc1_fault != s_ui.last_tc1_fault) {
        s_ui.dirty_hdr  = 1U;
        s_ui.dirty_full = 1U;
        s_ui.dirty_ft   = 1U;
    }

    if (toast_on != s_ui.last_toast_on || g_dy.toast_seq != s_ui.last_toast_seq) {
        s_ui.dirty_ft = 1U;
    }

    if (s_ui.scr == DY_SCR_HOME && pv_c != s_ui.last_pv) {
        s_ui.dirty_full = 1U;
    } else if (s_ui.scr == DY_SCR_RUN) {
        if (pv_c != s_ui.last_pv || sp_c != s_ui.last_sp || g_dy.out_permille != s_ui.last_out ||
            g_dy.step_idx != s_ui.last_step || g_dy.hold_elapsed_s != s_ui.last_hold_s ||
            el_min != s_ui.last_elapsed_min ||
            g_dy.hist_count != s_ui.last_hist_cnt ||
            (g_dy.wait_confirm && blink_hs != s_ui.last_blink_half_s)) {
            s_ui.dirty_full = 1U;
        }
    }

    if (s_ui.dirty_hdr) {
        draw_header();
        s_ui.dirty_hdr = 0U;
    }

    if (s_ui.dirty_full) {
        if (g_dy.alarm != DY_ALARM_NONE) {
            draw_alarm_overlay();
        } else {
            build_menu();
            switch (s_ui.scr) {
            case DY_SCR_HOME:
                draw_home();
                break;
            case DY_SCR_RUN:
                draw_run_screen();
                break;
            case DY_SCR_SET:
                dy_gfx_fill_rect(0, 32, (int16_t)DY_LCD_W, 258, DY_COL_BG);
                draw_menu_list((int16_t)DY_LCD_W);
                break;
            case DY_SCR_CAT:
                dy_gfx_fill_rect(0, 32, 266, 258, DY_COL_BG);
                draw_menu_list(266);
                draw_cat_panel();
                break;
            case DY_SCR_MAT:
                dy_gfx_fill_rect(0, 32, 266, 258, DY_COL_BG);
                draw_menu_list(266);
                {
                    uint8_t ci    = safe_cat_idx(s_ui.cat);
                    uint8_t first = DY_CATS[ci].first_mat;
                    uint8_t cnt   = DY_CATS[ci].mat_count;
                    if (s_ui.cur < cnt) {
                        draw_mat_panel((uint8_t)(first + s_ui.cur));
                    } else {
                        dy_gfx_fill_rect(266, 32, 214, 258, DY_COL_PANEL_SUB);
                    }
                }
                break;
            case DY_SCR_MDET:
                dy_gfx_fill_rect(0, 32, 266, 258, DY_COL_BG);
                draw_menu_list(266);
                draw_mat_panel(s_ui.pk_mat);
                break;
            case DY_SCR_LEARN:
                dy_gfx_fill_rect(0, 32, 276, 258, DY_COL_BG);
                draw_menu_list(276);
                draw_learn_panel();
                break;
            case DY_SCR_AUTO:
            case DY_SCR_MANUAL:
            default:
                dy_gfx_fill_rect(0, 32, 298, 258, DY_COL_BG);
                draw_menu_list(298);
                draw_summary_panel();
                break;
            }
            if (s_ui.repeat_dlg) {
                draw_repeat_modal();
            }
        }
        s_ui.dirty_full = 0U;
    }

    if (s_ui.dirty_ft) {
        draw_footer();
        s_ui.dirty_ft = 0U;
    }

    s_ui.last_running      = g_dy.running;
    s_ui.last_paused       = g_dy.paused;
    s_ui.last_wait         = g_dy.wait_confirm;
    s_ui.last_done         = g_dy.done;
    s_ui.last_door         = g_dy.door_open;
    s_ui.last_heat         = heat;
    s_ui.last_tc1_fault    = g_dy.tc1_fault;
    s_ui.last_alarm_still  = alarm_still;
    s_ui.last_alarm        = g_dy.alarm;
    s_ui.last_pv           = pv_c;
    s_ui.last_sp           = sp_c;
    s_ui.last_out          = g_dy.out_permille;
    s_ui.last_step         = g_dy.step_idx;
    s_ui.last_hold_s       = g_dy.hold_elapsed_s;
    s_ui.last_elapsed_min  = el_min;
    s_ui.last_hist_cnt     = g_dy.hist_count;
    s_ui.last_toast_on     = toast_on;
    s_ui.last_toast_seq    = g_dy.toast_seq;
    s_ui.last_blink_half_s = blink_hs;
}

dy_screen_t dy_ui_current_screen(void)
{
    return s_ui.scr;
}

void dy_ui_set_screen_for_test(dy_screen_t scr, uint8_t cur)
{
    s_ui.scr        = scr;
    s_ui.cur        = cur;
    s_ui.off        = 0U;
    s_ui.edit       = 0U;
    s_ui.dirty_full = 1U;
    s_ui.dirty_hdr  = 1U;
    s_ui.dirty_ft   = 1U;
    build_menu();
}
