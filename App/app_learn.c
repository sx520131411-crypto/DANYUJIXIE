/* ============================================================================
 * 模块名称：实测硬度循环自学习实现（App/app_learn.c）
 * 模块职责：
 *   - 维护 31 个 MRU（最近最少使用）材料学习槽位，每槽位保存 15 条环形样本。
 *   - 按 10~15 次滑动窗口对偏差做【相近尺寸 2 倍加权平均】与【±误差评估】。
 *   - 自动打包写入第 61 页 Flash（2000 B，8 字节对齐 + CRC16-CCITT 校验）。
 * 注意事项：
 *   - 传入的 base_pred_hrc 必须是“材料纯理论曲线值”（不叠加旧学习偏差也不叠加全局人工微调），
 *     已学习材料直接采用自学习修正量（不再与全局人工微调重复叠加），防止循环录入时偏移发散或漂移。
 * ============================================================================ */

#include "app_learn.h"
#include "app_ctrl.h"
#include "bsp_port.h"
#include <string.h>

/* 编译期尺寸检查：保证不超过 1 页 2048 B 且为 STM32G0 双字(8B)整数倍 */
typedef char dy_chk_slot_sz[(sizeof(dy_learn_slot_t) == 64U) ? 1 : -1];
typedef char dy_chk_store_sz[(sizeof(dy_learn_store_t) <= 2048U &&
                              (sizeof(dy_learn_store_t) % 8U) == 0U) ? 1 : -1];

static dy_learn_store_t s_store;

/* 计算学习存储区 CRC16-CCITT */
static uint16_t learn_crc(const dy_learn_store_t *st)
{
    return dy_crc16_ccitt((const uint8_t *)st,
                          (uint32_t)((const uint8_t *)&st->crc16 - (const uint8_t *)st));
}

/* 写入 Flash（先刷新元数据、序列号和 CRC16） */
static uint8_t learn_save(void)
{
    s_store.magic     = DY_LEARN_MAGIC;
    s_store.version   = DY_LEARN_VER;
    s_store.reserved0 = 0U;
    s_store.write_seq++;
    s_store.pad       = 0U;
    s_store.crc16     = learn_crc(&s_store);
    return dy_port_nvm_write(DY_NVM_SLOT_LEARN, &s_store, sizeof(s_store));
}

/* 清空内存学习库 */
static void learn_reset_mem(void)
{
    memset(&s_store, 0, sizeof(s_store));
    s_store.magic   = DY_LEARN_MAGIC;
    s_store.version = DY_LEARN_VER;
    s_store.crc16   = learn_crc(&s_store);
}

/* 查找材料槽位下标，未找到返回 -1 */
static int8_t find_slot(uint8_t mat_idx)
{
    uint8_t i;
    for (i = 0U; i < s_store.slot_used && i < DY_LEARN_MAX_SLOTS; i++) {
        if (s_store.slots[i].used && s_store.slots[i].mat_idx == mat_idx) {
            return (int8_t)i;
        }
    }
    return -1;
}

/* 将指定槽位提升至 slots[0]（最近使用优先，避免常用材料被淘汰） */
static void promote_slot(uint8_t idx)
{
    dy_learn_slot_t tmp;
    if (idx == 0U || idx >= s_store.slot_used || idx >= DY_LEARN_MAX_SLOTS) {
        return;
    }
    tmp = s_store.slots[idx];
    memmove(&s_store.slots[1], &s_store.slots[0], (size_t)idx * sizeof(dy_learn_slot_t));
    s_store.slots[0] = tmp;
}

/* 规范化学习窗口到 10..15 次 */
static uint8_t clamp_win(uint8_t win_n)
{
    if (win_n < DY_LEARN_MIN_WIN) {
        return DY_LEARN_MIN_WIN;
    }
    if (win_n > DY_LEARN_MAX_WIN) {
        return DY_LEARN_MAX_WIN;
    }
    return win_n;
}

void dy_learn_init(void)
{
    uint8_t ok = 0U;
    memset(&s_store, 0, sizeof(s_store));

    if (dy_port_nvm_read(DY_NVM_SLOT_LEARN, &s_store, sizeof(s_store)) &&
        s_store.magic == DY_LEARN_MAGIC &&
        s_store.version == DY_LEARN_VER &&
        s_store.slot_used <= DY_LEARN_MAX_SLOTS &&
        s_store.crc16 == learn_crc(&s_store)) {
        uint8_t i;
        ok = 1U;
        for (i = 0U; i < s_store.slot_used; i++) {
            const dy_learn_slot_t *sl = &s_store.slots[i];
            if (sl->used &&
                (sl->mat_idx >= DY_MAT_COUNT ||
                 sl->count > DY_LEARN_MAX_SAMPLES ||
                 sl->head >= DY_LEARN_MAX_SAMPLES)) {
                ok = 0U;
                break;
            }
        }
    }
    if (!ok) {
        learn_reset_mem();
    }
}

uint8_t dy_learn_record(uint8_t mat_idx, uint16_t d_mm,
                        uint8_t actual_hrc, int16_t base_pred_hrc)
{
    int8_t pos;
    int32_t err;
    dy_learn_slot_t *sl;

    if (mat_idx >= DY_MAT_COUNT) {
        return 0U;
    }
    if (d_mm < 1U) {
        d_mm = 1U;
    } else if (d_mm > 1000U) {
        d_mm = 1000U;
    }
    if (actual_hrc < 12U) {
        actual_hrc = 12U;
    } else if (actual_hrc > 70U) {
        actual_hrc = 70U;
    }

    err = (int32_t)actual_hrc - (int32_t)base_pred_hrc;
    if (err < -25L) {
        err = -25L;
    } else if (err > 25L) {
        err = 25L;
    }

    pos = find_slot(mat_idx);
    if (pos >= 0) {
        promote_slot((uint8_t)pos);
        sl = &s_store.slots[0];
    } else {
        uint8_t keep = s_store.slot_used;
        if (keep >= DY_LEARN_MAX_SLOTS) {
            keep = (uint8_t)(DY_LEARN_MAX_SLOTS - 1U);
        }
        if (keep > 0U) {
            memmove(&s_store.slots[1], &s_store.slots[0],
                    (size_t)keep * sizeof(dy_learn_slot_t));
        }
        sl = &s_store.slots[0];
        memset(sl, 0, sizeof(*sl));
        sl->mat_idx = mat_idx;
        sl->used    = 1U;
        if (s_store.slot_used < DY_LEARN_MAX_SLOTS) {
            s_store.slot_used++;
        }
    }

    sl->samples[sl->head].d_mm       = d_mm;
    sl->samples[sl->head].actual_hrc = actual_hrc;
    sl->samples[sl->head].err_hrc    = (int8_t)err;
    sl->head = (uint8_t)((sl->head + 1U) % DY_LEARN_MAX_SAMPLES);
    if (sl->count < DY_LEARN_MAX_SAMPLES) {
        sl->count++;
    }

    return learn_save();
}

void dy_learn_eval(uint8_t mat_idx, uint16_t cur_d_mm, uint8_t win_n,
                   dy_learn_stats_t *out)
{
    int8_t pos;
    uint8_t eff_win;
    const dy_learn_slot_t *sl;
    uint8_t n, k;
    int32_t sum_act = 0L;
    int32_t sum_w_err = 0L;
    int32_t sum_w = 0L;
    int32_t sum_abs_x10 = 0L;
    uint16_t tol;
    int32_t corr;
    int32_t spr;

    if (!out) {
        return;
    }
    eff_win = clamp_win(win_n);
    memset(out, 0, sizeof(*out));
    out->win_n      = eff_win;
    out->spread_hrc = 3U; /* 未学习材料默认参考误差 ±3 HRC */

    if (mat_idx >= DY_MAT_COUNT) {
        return;
    }
    pos = find_slot(mat_idx);
    if (pos < 0) {
        return;
    }
    sl = &s_store.slots[pos];
    if (sl->count == 0U) {
        return;
    }

    n = (sl->count < eff_win) ? sl->count : eff_win;
    out->sample_cnt = n;
    out->total_cnt  = sl->count;

    /* 尺寸相近容差：至少 10 mm 或当前厚度的 1/3 */
    tol = (uint16_t)(cur_d_mm / 3U);
    if (tol < 10U) {
        tol = 10U;
    }

    /* 从最新一条样本向历史方向遍历 n 条 */
    for (k = 0U; k < n; k++) {
        uint8_t si = (uint8_t)((sl->head + DY_LEARN_MAX_SAMPLES - 1U - k) %
                               DY_LEARN_MAX_SAMPLES);
        const dy_learn_sample_t *sp = &sl->samples[si];
        int32_t w = 1L;

        if (cur_d_mm > 0U) {
            int32_t diff_d = (int32_t)sp->d_mm - (int32_t)cur_d_mm;
            if (diff_d < 0L) {
                diff_d = -diff_d;
            }
            if (diff_d <= (int32_t)tol) {
                w = 2L; /* 尺寸相近记录占 2 倍权重 */
            }
        }
        sum_act   += (int32_t)sp->actual_hrc;
        sum_w_err += (int32_t)sp->err_hrc * w;
        sum_w     += w;
    }

    out->avg_actual_x10 = (int16_t)dy_div_round(sum_act * 10L, (int32_t)n);
    out->avg_err_x10    = (int16_t)dy_div_round(sum_w_err * 10L, sum_w);

    corr = dy_div_round((int32_t)out->avg_err_x10, 10L);
    if (corr < -15L) {
        corr = -15L;
    } else if (corr > 15L) {
        corr = 15L;
    }
    out->corr_hrc = (int8_t)corr;

    /* 计算平均绝对残差，确定预计 ±误差半宽 */
    for (k = 0U; k < n; k++) {
        uint8_t si = (uint8_t)((sl->head + DY_LEARN_MAX_SAMPLES - 1U - k) %
                               DY_LEARN_MAX_SAMPLES);
        int32_t d = (int32_t)sl->samples[si].err_hrc * 10L - (int32_t)out->avg_err_x10;
        if (d < 0L) {
            d = -d;
        }
        sum_abs_x10 += d;
    }

    if (n == 1U) {
        spr = 2L;
    } else {
        int32_t mad_x10 = sum_abs_x10 / (int32_t)n;
        spr = (mad_x10 + 9L) / 10L;
        if (spr < 1L) {
            spr = 1L;
        } else if (spr > 8L) {
            spr = 8L;
        }
        if (n < 4U && spr < 2L) {
            spr = 2L;
        }
    }
    out->spread_hrc = (uint8_t)spr;
}

uint8_t dy_learn_get_recent(uint8_t mat_idx, dy_learn_sample_t *out_arr,
                            uint8_t max_n)
{
    int8_t pos;
    const dy_learn_slot_t *sl;
    uint8_t n, k;

    if (!out_arr || max_n == 0U || mat_idx >= DY_MAT_COUNT) {
        return 0U;
    }
    pos = find_slot(mat_idx);
    if (pos < 0) {
        return 0U;
    }
    sl = &s_store.slots[pos];
    n = (sl->count < max_n) ? sl->count : max_n;
    for (k = 0U; k < n; k++) {
        uint8_t si = (uint8_t)((sl->head + DY_LEARN_MAX_SAMPLES - 1U - k) %
                               DY_LEARN_MAX_SAMPLES);
        out_arr[k] = sl->samples[si];
    }
    return n;
}

uint8_t dy_learn_clear_mat(uint8_t mat_idx)
{
    int8_t pos = find_slot(mat_idx);
    uint8_t tail;
    if (pos < 0) {
        return 1U;
    }
    tail = (uint8_t)(s_store.slot_used - 1U - (uint8_t)pos);
    if (tail > 0U && (uint8_t)pos + 1U < DY_LEARN_MAX_SLOTS) {
        memmove(&s_store.slots[pos], &s_store.slots[pos + 1],
                (size_t)tail * sizeof(dy_learn_slot_t));
    }
    if (s_store.slot_used > 0U) {
        s_store.slot_used--;
        memset(&s_store.slots[s_store.slot_used], 0, sizeof(dy_learn_slot_t));
    }
    return learn_save();
}

uint8_t dy_learn_clear_all(void)
{
    learn_reset_mem();
    return learn_save();
}
