#ifndef APP_MATERIAL_H
#define APP_MATERIAL_H

/* ============================================================================
 * 模块名称：金属材料库与纯整数工艺计算模块（App/app_material.h）
 * 模块职责：
 *   1. 收录 20 类 160 种（淬火温度 <= 1000C）常用金属材料的热处理规范与回火硬度曲线。
 *   2. 提供纯整数运算：有效厚度 D、形状系数 K、工件重量、预热/淬火/回火/退火工艺参数、
 *      目标硬度与回火温度双向查表、随炉冷却时长估算。
 * 常见修改点：
 *   - 新增或微调牌号参数：修改 App/app_material.c 的 DY_CATS[] 与 DY_MATS[]（保持 first_mat 连续）
 *   - 调整退火默认保温倍率/出炉温度策略：修改 dy_calc_anneal_hold_min() 与 dy_calc_auto_process_ex()
 * 注意事项：
 *   - 单片机无硬件浮点单元（STM32G070 为 M0+），本模块全部使用 32/64 位整数运算
 * ============================================================================ */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DY_CAT_COUNT      20U
#define DY_MAT_COUNT      160U
#define DY_TEMPER_PTS     7U

typedef enum {
    DY_SHAPE_BLOCK = 0,
    DY_SHAPE_ROUND = 1
} dy_shape_t;

typedef enum {
    DY_PROC_QUENCH_ONLY   = 0, /* 仅淬火 */
    DY_PROC_QUENCH_TEMPER = 1, /* 淬火+回火 (150~500 C) */
    DY_PROC_QT            = 2, /* 调质 (500~650 C, >=90 min) */
    DY_PROC_ANNEAL        = 3  /* 退火（升温 -> 保温 -> 随炉缓冷） */
} dy_proc_type_t;

typedef enum {
    DY_ANN_FULL   = 0, /* 完全退火 */
    DY_ANN_SPHER  = 1, /* 球化退火 */
    DY_ANN_SOFT   = 2, /* 软化退火 */
    DY_ANN_STRESS = 3, /* 去应力退火 */
    DY_ANN_RECRYS = 4, /* 再结晶退火 */
    DY_ANN_ISO    = 5, /* 等温退火（高温保温 -> 降至等温 -> 等温保温 -> 随炉缓冷） */
    DY_ANN_COUNT  = 6
} dy_anneal_kind_t;

typedef struct {
    const char *name;
    int16_t     curve[DY_TEMPER_PTS]; /* Base HRC at 150,200,300,400,500,600,650 C */
    int16_t     quench_hrc;
    uint8_t     first_mat;
    uint8_t     mat_count;
    uint8_t     anneal_type;          /* dy_anneal_kind_t */
    uint8_t     anneal_cool_c_div5;   /* Default furnace-cool unload temp / 5 (e.g. 100 = 500 C) */
} dy_category_t;

typedef struct {
    const char *name;
    int16_t     quench_c;     /* Recommended quench temperature (C) */
    int16_t     def_temper_c; /* Recommended temper temperature (C) */
    uint8_t     alpha_x10;    /* Material factor * 10: 12, 15, or 20 */
    int8_t      hrc_offset;   /* Offset added to category base curve */
    uint8_t     cat_idx;      /* Category index 0..19 */
    uint8_t     anneal_c_div5;/* Recommended annealing temperature / 5 (e.g. 162 = 810 C) */
    const char *medium;       /* Quenching medium */
    const char *usage;        /* Typical application */
} dy_material_t;

typedef struct {
    uint8_t  mat_idx;       /* 0..159 */
    uint8_t  shape;         /* dy_shape_t */
    uint16_t len_mm;        /* Block L (5..1000) */
    uint16_t wid_mm;        /* Block W (5..1000) */
    uint16_t hei_mm;        /* Block H (5..1000) */
    uint16_t dia_mm;        /* Round D (5..300) */
    uint16_t rnd_len;       /* Round Ln (5..1000) */
    uint16_t count;         /* Quantity n (1..200) */
    uint8_t  proc_type;     /* dy_proc_type_t */
    int16_t  target_hrc;
    uint8_t  do_temper;     /* 0 or 1 */
    int16_t  temper_c;
    uint16_t temper_min;
    int16_t  anneal_c;      /* 退火温度 (300..950 C) */
    uint16_t anneal_min;    /* 退火保温时间 (15..600 min) */
    int16_t  anneal_cool_c; /* 退火随炉缓冷出炉温度 (150..650 C) */
    uint8_t  anneal_mode;   /* 用户所选退火方式 (dy_anneal_kind_t: 0..5) */
    uint8_t  anneal_rsv;    /* 对齐预留 */
    int16_t  iso_c;         /* 等温退火等温温度 (400..750 C, 仅 DY_ANN_ISO 生效) */
    uint16_t iso_min;       /* 等温退火等温保温 (15..600 min, 仅 DY_ANN_ISO 生效) */
} dy_auto_cfg_t;

typedef struct {
    uint8_t  preheat;
    int16_t  preheat_c;
    uint16_t preheat_min;
    int16_t  quench_c;
    uint16_t rate_c_min; /* 0 = fastest */
    uint16_t quench_min;
    uint8_t  do_temper;
    int16_t  temper_c;
    uint16_t temper_min;
} dy_manual_cfg_t;

typedef struct {
    uint16_t d_mm;     /* Effective thickness D */
    uint16_t k_x100;   /* Shape factor K * 100 (100..200) */
    uint32_t weight_g; /* Total workpiece weight in grams */
} dy_geom_t;

typedef struct {
    uint8_t   preheat;
    int16_t   preheat_c;
    uint16_t  preheat_min;
    int16_t   quench_c;
    uint16_t  rate_c_min;
    uint16_t  quench_min;
    uint8_t   do_temper;
    int16_t   temper_c;
    uint16_t  temper_min;
    uint8_t   proc_type;
    int16_t   est_hrc;
    dy_geom_t geom;
    uint16_t  cool_rate_c_h; /* 退火控速缓冷速率 (0=自然随炉冷, 10..300 C/h) */
    uint8_t   mat_idx;       /* 自动模式所用材料索引 (0..159) */
    uint8_t   anneal_type;   /* dy_anneal_kind_t */
    int16_t   iso_c;         /* 等温退火温度 (C) */
    uint16_t  iso_min;       /* 等温退火保温时间 (min) */
} dy_proc_params_t;

extern const int16_t       DY_TEMPER_TEMPS[DY_TEMPER_PTS];
extern const dy_category_t DY_CATS[DY_CAT_COUNT];
extern const dy_material_t DY_MATS[DY_MAT_COUNT];

/* Integer rounding helper matching JS dq(n, d) = Math.trunc((2*n + (n<0?-d:d)) / (2*d)) */
int32_t dy_div_round(int32_t n, int32_t d);

/* Material curve & hardness conversion (pure integer) */
void    dy_mat_get_curve(uint8_t mat_idx, int16_t out_curve[DY_TEMPER_PTS]);
int16_t dy_mat_quench_hrc(uint8_t mat_idx);
int16_t dy_mat_hrc_of_temp(uint8_t mat_idx, int16_t temp_c);
int16_t dy_mat_temp_of_hrc(uint8_t mat_idx, int16_t hrc);
int16_t dy_mat_temp_of_hrc_5c(uint8_t mat_idx, int16_t hrc);
void    dy_mat_hrc_range(uint8_t mat_idx, uint8_t proc_type, int8_t hrc_corr,
                         int16_t *min_hrc, int16_t *max_hrc);

/* Annealing helpers (all 160 materials) */
int16_t     dy_mat_anneal_c(uint8_t mat_idx);
uint8_t     dy_mat_anneal_type(uint8_t mat_idx);
const char *dy_mat_anneal_type_name(uint8_t anneal_type);
int16_t     dy_mat_anneal_cool_c(uint8_t mat_idx);
uint16_t    dy_calc_anneal_hold_min(uint16_t quench_min, uint8_t hold_x10);
void        dy_auto_apply_anneal_mode(dy_auto_cfg_t *a, uint8_t mode,
                                      int16_t def_cool_c, uint8_t hold_x10);
void        dy_auto_apply_anneal_defaults(dy_auto_cfg_t *a, int16_t def_cool_c, uint8_t hold_x10);

/* Auto defaults & geometry/process calculations */
void     dy_auto_apply_defaults(dy_auto_cfg_t *a, int8_t hrc_corr);
void     dy_auto_on_hrc_changed(dy_auto_cfg_t *a, int8_t hrc_corr);
void     dy_auto_on_temper_changed(dy_auto_cfg_t *a, int8_t hrc_corr);
void     dy_auto_update_temper_hold(dy_auto_cfg_t *a);

void     dy_calc_geom(const dy_auto_cfg_t *a, dy_geom_t *out);
uint16_t dy_calc_temper_hold_min(uint16_t d_mm, uint8_t proc_type);
void     dy_calc_auto_process(const dy_auto_cfg_t *a, int8_t hrc_corr, dy_proc_params_t *out);
void     dy_calc_auto_process_ex(const dy_auto_cfg_t *a, int8_t hrc_corr,
                                 uint8_t anneal_hold_x10, uint16_t anneal_cool_rate,
                                 dy_proc_params_t *out);
void     dy_calc_manual_process(const dy_manual_cfg_t *m, dy_proc_params_t *out);

uint16_t dy_est_cool_min(int16_t quench_c, int16_t temper_c);
uint16_t dy_est_total_min(const dy_proc_params_t *p);

#ifdef __cplusplus
}
#endif

#endif /* APP_MATERIAL_H */
