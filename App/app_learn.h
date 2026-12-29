#ifndef APP_LEARN_H
#define APP_LEARN_H

/* ============================================================================
 * 模块名称：实测硬度循环自学习模块（App/app_learn.h）
 * 模块职责：
 *   1. 按“材料牌号”独立维护一个循环学习记录队列（容量 15 次，窗口可设 10~15 次），
 *      每次记录【工件有效厚度 D(mm)、实测硬度 HRC、与理论值的偏差 err】。
 *   2. 纯整数计算窗口内的“平均实测硬度”、“尺寸加权平均偏差(0.1 HRC)”、
 *      “自动修正量(HRC)”及“±误差范围”，供控温/工艺计算与主界面实时显示。
 *   3. 占用 STM32 内部 Flash 独立一页（第 61 页 DY_NVM_SLOT_LEARN，2 KB + CRC16），
 *      支持最多 31 种常用材料同时长期记忆，超出后按最近最少使用(LRU)平滑淘汰。
 * 常见修改点：
 *   - 调整默认/最大循环次数：修改 DY_LEARN_MIN_WIN / DY_LEARN_MAX_WIN / DY_LEARN_DEF_WIN
 *   - 调整相同尺寸加权范围：修改 app_learn.c 中 dy_learn_eval() 的 tol 计算
 * 注意事项：
 *   - 禁止使用浮点运算和 malloc；所有写入自动带 CRC16 校验并喂看门狗。
 * ============================================================================ */

#include <stdint.h>
#include "app_material.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DY_LEARN_MAGIC       0x44594C31UL /* 'DYL1' */
#define DY_LEARN_VER         1U
#define DY_LEARN_MAX_SAMPLES 15U
#define DY_LEARN_MIN_WIN     10U
#define DY_LEARN_MAX_WIN     15U
#define DY_LEARN_DEF_WIN     12U
#define DY_LEARN_MAX_SLOTS   31U

/* 单条学习样本（4 字节） */
typedef struct {
    uint16_t d_mm;       /* 工件有效厚度 D (1..1000 mm) */
    uint8_t  actual_hrc; /* 实际测量硬度 (12..70 HRC) */
    int8_t   err_hrc;    /* 偏差 = 实测 - 理论基准 (-25..+25 HRC) */
} dy_learn_sample_t;

/* 单种材料的循环历史槽位（64 字节） */
typedef struct {
    uint8_t           mat_idx;                        /* 材料索引 0..159 */
    uint8_t           count;                          /* 历史有效条数 0..15 */
    uint8_t           head;                           /* 下一条写入下标 0..14 */
    uint8_t           used;                           /* 1=已启用 */
    dy_learn_sample_t samples[DY_LEARN_MAX_SAMPLES];  /* 环形样本数组 */
} dy_learn_slot_t;

/* 整页 Flash 掉电存储结构（2000 字节，严格 8 字节对齐 + CRC16） */
typedef struct {
    uint32_t        magic;
    uint16_t        version;
    uint8_t         slot_used;
    uint8_t         reserved0;
    uint32_t        write_seq;
    dy_learn_slot_t slots[DY_LEARN_MAX_SLOTS];
    uint16_t        crc16;
    uint16_t        pad;
} dy_learn_store_t;

/* 对外输出的纯整数统计结果（供自动计算与界面显示） */
typedef struct {
    uint8_t sample_cnt;     /* 当前学习窗口内有效样本数 (0..win_n) */
    uint8_t total_cnt;      /* 该材料累计记录条数 (0..15) */
    uint8_t win_n;          /* 生效窗口大小 (10..15) */
    int16_t avg_actual_x10; /* 窗口内实测硬度平均值 * 10 (例如 545 表示 54.5 HRC) */
    int16_t avg_err_x10;    /* 尺寸加权平均偏差 * 10 (例如 -15 表示 -1.5 HRC) */
    int8_t  corr_hrc;       /* 四舍五入后的自动硬度修正量 (-15..+15 HRC) */
    uint8_t spread_hrc;     /* 预计 ±误差半宽 (未学习=3, 已学习=1..8 HRC) */
} dy_learn_stats_t;

/* 从 Flash 读取学习记录并校验 CRC（上电时由 dy_ctrl_init 自动调用） */
void dy_learn_init(void);

/* 录入一条新的实测硬度样本（自动写入环形队列并保存 Flash） */
uint8_t dy_learn_record(uint8_t mat_idx, uint16_t d_mm,
                        uint8_t actual_hrc, int16_t base_pred_hrc);

/* 按指定循环窗口 win_n (10..15) 与当前工件厚度 cur_d_mm 评估偏差与误差范围 */
void dy_learn_eval(uint8_t mat_idx, uint16_t cur_d_mm, uint8_t win_n,
                   dy_learn_stats_t *out);

/* 按时间倒序读取最近记录（out_arr[0] 为最新一条），返回实际读取条数 */
uint8_t dy_learn_get_recent(uint8_t mat_idx, dy_learn_sample_t *out_arr,
                            uint8_t max_n);

/* 清除指定材料的学习记录并保存 Flash */
uint8_t dy_learn_clear_mat(uint8_t mat_idx);

/* 清除全部材料的学习记录并保存 Flash */
uint8_t dy_learn_clear_all(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_LEARN_H */
