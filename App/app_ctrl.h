#ifndef APP_CTRL_H
#define APP_CTRL_H

/* ============================================================================
 * 模块名称：淬火炉主控与安全状态机（App/app_ctrl.h）
 * 模块职责：
 *   1. 管理全机运行时状态 g_dy（设置参数 cfg、热电偶温度 pv_q4、步骤 steps、PID 输出、报警）。
 *   2. 实现整数 PID 控温（带 ±50C 积分分离、PV 微分滤波）、2 秒过零调功窗口（20 ms 一档）。
 *   3. 实现 E01~E06 六级联锁报警、声光提示节奏、顶部 Flash 掉电保存及断点续跑。
 *   4. 串联 app_learn 实测硬度自学习模块，向界面与自动模式提供综合修正量与预计硬度区间。
 * 常见修改点：
 *   - 调整系统默认出厂参数：修改 App/app_ctrl.c 中的 set_default_settings()
 *   - 调整报警触发阈值/蜂鸣器旋律：修改 check_alarms() 与 SND_PAT_*[]
 * 安全铁律：
 *   - dy_ctrl_isr_1ms() 在 1ms 中断执行，主循环卡死超 1 秒自动切断 SSR 与接触器允许脚
 * ============================================================================ */

#include <stdint.h>
#include "bsp_pins.h"
#include "app_material.h"
#include "app_learn.h"
#include "bsp_port.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DY_MAX_STEPS      8U
#define DY_HIST_CAP       240U
#define DY_SETTINGS_MAGIC 0x44595331UL /* 'DYS1' */
#define DY_SNAPSHOT_MAGIC 0x44595032UL /* 'DYP2' (含 hold_elapsed_s) */
#define DY_SETTINGS_VER   4U

typedef enum {
    DY_MODE_AUTO   = 0,
    DY_MODE_MANUAL = 1
} dy_run_mode_t;

typedef enum {
    DY_STEP_PREHEAT_RAMP = 0,
    DY_STEP_PREHEAT_HOLD = 1,
    DY_STEP_QUENCH_RAMP  = 2,
    DY_STEP_QUENCH_HOLD  = 3,
    DY_STEP_WAIT_QUENCH  = 4,
    DY_STEP_COOL         = 5,
    DY_STEP_WAIT_LOAD    = 6,
    DY_STEP_TEMPER_HOLD  = 7
} dy_step_type_t;

typedef enum {
    DY_ALARM_NONE = 0,
    DY_ALARM_E01  = 1, /* 超温报警 */
    DY_ALARM_E02  = 2, /* 热电偶断线 */
    DY_ALARM_E03  = 3, /* 两路测温偏差过大 */
    DY_ALARM_E04  = 4, /* 加热异常 */
    DY_ALARM_E05  = 5, /* 急停 */
    DY_ALARM_E06  = 6  /* 独立超温保护动作 */
} dy_alarm_code_t;

typedef enum {
    DY_EVT_NONE = 0,
    DY_EVT_ENC_DELTA,
    DY_EVT_ENC_CLICK,
    DY_EVT_ENC_LONG,
    DY_EVT_START,
    DY_EVT_STOP
} dy_evt_type_t;

typedef struct {
    dy_evt_type_t type;
    int16_t       delta; /* Signed detent steps */
    uint8_t       accel; /* 1, 5, or 10 */
} dy_event_t;

typedef struct {
    dy_step_type_t type;
    int16_t        target_c;
    uint16_t       hold_min;
    const char    *name;
    const char    *short_name;
} dy_step_t;

/* Padded to multiple of 8 bytes for STM32G0 double-word Flash programming */
typedef struct {
    uint32_t        magic;
    uint16_t        version;
    int16_t         over_c;      /* 900..1050, default 1030 */
    int16_t         cal_c;       /* -50..50, default 0 */
    int8_t          hrc_corr;    /* -10..10, default 0 */
    uint8_t         band_c;      /* 1..20, default 5 */
    uint8_t         power_rec;   /* 0=停止 (default), 1=继续 */
    uint8_t         buzz_vol;    /* 0=关, 10..100 %, default 80 */
    uint8_t         lcd_bright;  /* 10..100 %, default 80 */
    uint8_t         mon_tc;      /* 0=关 (default), 1=开 */
    uint16_t        pid_kp_x10;       /* 1..200 (0.1..20.0 %/C), default 35 (3.5) */
    uint16_t        pid_ti_s;         /* 0..3600 s, default 400 */
    uint16_t        pid_td_s;         /* 0..600 s, default 80 */
    int16_t         anneal_cool_c;    /* 退火默认出炉温度 (150..600 C, 默认 500) */
    uint16_t        anneal_cool_rate; /* 退火控速缓冷 (0=自然随炉冷, 10..300 C/h, 默认 0) */
    uint8_t         anneal_hold_x10;  /* 退火保温倍率 * 10 (10..25, 默认 15=1.5倍) */
    uint8_t         learn_en;         /* 实测硬度自学习开关 (0=关, 1=开, 默认 1) */
    uint8_t         learn_win;        /* 每种材料循环学习次数 (10..15, 默认 12) */
    uint8_t         reserved1;
    dy_auto_cfg_t   auto_cfg;
    dy_manual_cfg_t manual_cfg;
    uint16_t        crc16;
    uint16_t        pad[4];
} dy_settings_t;

/* Padded to multiple of 8 bytes for STM32G0 double-word Flash programming */
typedef struct {
    uint32_t         magic;
    uint8_t          active;
    uint8_t          mode;
    uint8_t          step_idx;
    uint8_t          reserved0;
    uint32_t         elapsed_s;
    uint32_t         hold_elapsed_s;
    dy_proc_params_t params;
    uint16_t         crc16;
    uint16_t         pad[3];
} dy_snapshot_t;

typedef struct {
    dy_settings_t    cfg;

    /* Debounced hardware inputs */
    uint8_t          door_open;
    uint8_t          estop;
    uint8_t          ovp;

    /* Thermocouple measurements (0.25 C units) */
    int16_t          tc1_q4;
    int16_t          tc2_q4;
    int16_t          pv_q4;        /* tc1_q4 + cal_c * 4 */
    uint8_t          tc1_fault;
    uint8_t          tc2_fault;
    uint8_t          tc_dev_fault; /* >30 C for 5 s */

    /* Active run state */
    uint8_t          running;
    uint8_t          paused;       /* User pause dialog */
    uint8_t          wait_confirm; /* Waiting for operator Start button */
    uint8_t          done;
    uint8_t          mode;
    uint8_t          has_last_run;  /* 是否已有历史运行，用于主界面快捷批量再启 */
    uint8_t          last_run_mode; /* 上次运行模式: DY_MODE_AUTO / DY_MODE_MANUAL */
    uint16_t         batch_no;      /* 当前连续批次编号 */
    dy_proc_params_t proc;
    dy_step_t        steps[DY_MAX_STEPS];
    uint8_t          step_count;
    uint8_t          step_idx;
    uint32_t         run_elapsed_s;
    uint32_t         hold_elapsed_s;

    /* PID & SSR */
    int16_t          sp_q4;        /* Current setpoint in 0.25 C */
    uint16_t         out_permille; /* 0..1000 */
    uint16_t         power_w;      /* 0..3000 */
    uint16_t         curr_da;      /* 0..136 (0.1 A) */

    /* Alarms */
    dy_alarm_code_t  alarm;

    /* Toast status message (non-blocking) */
    char             toast_msg[64];
    uint32_t         toast_until_ms;
    uint32_t         toast_seq;

    /* Trend history for chart */
    int16_t          hist_pv[DY_HIST_CAP];
    int16_t          hist_sp[DY_HIST_CAP];
    uint16_t         hist_count;
    uint16_t         hist_dt_s;
} dy_ctrl_state_t;

extern dy_ctrl_state_t g_dy;

uint16_t dy_crc16_ccitt(const uint8_t *data, uint32_t len);

void dy_ctrl_init(void);
void dy_ctrl_factory_reset(void);
void dy_ctrl_save_settings_if_dirty(void);

/* Main loop polling & event queue */
void    dy_ctrl_poll(void);
void    dy_ctrl_render_service(void); /* 刷屏期间逐行调用：心跳 + 5 ms 输入采样 */
uint8_t dy_ctrl_pop_event(dy_event_t *evt);

/* Process control actions */
uint8_t dy_ctrl_start(dy_run_mode_t mode);
void    dy_ctrl_stop_abort(void);
void    dy_ctrl_set_pause(uint8_t pause);
void    dy_ctrl_confirm_wait(void);
void    dy_ctrl_finish_done(void);

/* Alarm & hardware helpers */
uint8_t dy_ctrl_alarm_still_active(void);
uint8_t dy_ctrl_ack_alarm(void);
void    dy_ctrl_toast(const char *msg);
void    dy_ctrl_apply_brightness(void);
void    dy_ctrl_preview_volume(void);

/* Status helpers */
int16_t     dy_ctrl_pv_c(void);
int16_t     dy_ctrl_sp_c(void);
const char *dy_ctrl_alarm_title(dy_alarm_code_t code);
const char *dy_ctrl_alarm_desc(dy_alarm_code_t code);
uint8_t     dy_ctrl_is_heating_active(void);

/* Step preview builder & hardness-learning process helpers (also used by UI) */
uint8_t dy_ctrl_build_steps(const dy_proc_params_t *p, dy_step_t out_steps[DY_MAX_STEPS]);
int8_t  dy_ctrl_eff_hrc_corr(uint8_t mat_idx, uint16_t d_mm);
void    dy_ctrl_calc_auto(const dy_auto_cfg_t *a, dy_proc_params_t *out, dy_learn_stats_t *opt_stats);
void    dy_ctrl_get_est_hrc_range(const dy_auto_cfg_t *a, int16_t *est_hrc,
                                  int16_t *hrc_min, int16_t *hrc_max,
                                  dy_learn_stats_t *opt_stats);

/* 1 ms hardware timer / SysTick hook (ISR-safe) */
void dy_ctrl_isr_1ms(void);

/* Simulation helpers (deterministic time advance without wall-clock delays) */
void dy_ctrl_sim_step_1s(void);
void dy_ctrl_sim_sample_tc(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_CTRL_H */
