/* ============================================================================
 * 模块名称：PC 端全页面界面仿真与截图导出程序（sim/sim_main.c）
 * 模块职责：模拟编码器与按键操作遍历 9 个界面（含退火、硬度自学习、主界面误差显示），生成 18 张图
 * ============================================================================ */
#include <stdio.h>
#include <assert.h>
#include "bsp_port.h"
#include "app_ctrl.h"
#include "app_learn.h"
#include "app_ui.h"
#include "bsp_sim.h"

static void send_evt(dy_evt_type_t type, int16_t delta, uint8_t accel)
{
    dy_event_t e;
    e.type  = type;
    e.delta = delta;
    e.accel = accel;
    dy_ui_handle_event(&e);
    dy_ui_render(0U);
}

static void sim_step_n_sec(uint32_t secs)
{
    uint32_t i;
    for (i = 0UL; i < secs; i++) {
        sim_advance_ms(1000UL);
        sim_step_plant_1s(g_dy.out_permille);
        dy_ctrl_sim_sample_tc();
        dy_ctrl_sim_step_1s();
    }
    dy_ui_render(0U);
}

static void sync_inputs_now(void)
{
    uint8_t i;
    for (i = 0U; i < 6U; i++) {
        sim_advance_ms(10UL);
        dy_ctrl_poll();
    }
}

int main(void)
{
    dy_port_lcd_init();
    dy_ctrl_init();
    dy_ui_init();
    dy_ui_render(1U);

    /* 01: Home screen */
    assert(dy_ui_current_screen() == DY_SCR_HOME);
    assert(sim_save_ppm("sim/screenshots/01_home.ppm"));

    /* Enter Auto Mode -> 02: Auto */
    send_evt(DY_EVT_ENC_CLICK, 0, 1U);
    assert(dy_ui_current_screen() == DY_SCR_AUTO);

    /* Change proc_type to 淬火+回火 so preview & curve look rich */
    /* Row 0=材料, 1=形状, 2=长, 3=宽, 4=高, 5=数量, 6=工艺类型 */
    send_evt(DY_EVT_ENC_DELTA, 1, 1U);
    send_evt(DY_EVT_ENC_DELTA, 1, 1U);
    send_evt(DY_EVT_ENC_DELTA, 1, 1U);
    send_evt(DY_EVT_ENC_DELTA, 1, 1U);
    send_evt(DY_EVT_ENC_DELTA, 1, 1U);
    send_evt(DY_EVT_ENC_DELTA, 1, 1U);
    send_evt(DY_EVT_ENC_CLICK, 0, 1U); /* Edit 工艺类型 */
    send_evt(DY_EVT_ENC_DELTA, 1, 1U); /* 淬火+回火 */
    send_evt(DY_EVT_ENC_CLICK, 0, 1U); /* Confirm */
    assert(sim_save_ppm("sim/screenshots/02_auto.ppm"));

    /* Navigate to Material Category (Row 0) -> 03: CAT */
    dy_ui_set_screen_for_test(DY_SCR_AUTO, 0U);
    send_evt(DY_EVT_ENC_CLICK, 0, 1U);
    assert(dy_ui_current_screen() == DY_SCR_CAT);
    send_evt(DY_EVT_ENC_DELTA, 1, 1U); /* 高碳钢 */
    send_evt(DY_EVT_ENC_DELTA, 1, 1U); /* 碳素工具钢 */
    assert(sim_save_ppm("sim/screenshots/03_cat.ppm"));

    /* Enter MAT -> 04: MAT */
    send_evt(DY_EVT_ENC_CLICK, 0, 1U);
    assert(dy_ui_current_screen() == DY_SCR_MAT);
    send_evt(DY_EVT_ENC_DELTA, 1, 1U); /* T8 */
    assert(sim_save_ppm("sim/screenshots/04_mat.ppm"));

    /* Enter MDET -> 05: MDET */
    send_evt(DY_EVT_ENC_CLICK, 0, 1U);
    assert(dy_ui_current_screen() == DY_SCR_MDET);
    assert(sim_save_ppm("sim/screenshots/05_mdet.ppm"));

    /* Confirm pick T8 -> returns to AUTO */
    send_evt(DY_EVT_ENC_CLICK, 0, 1U);
    assert(dy_ui_current_screen() == DY_SCR_AUTO);

    /* Inspect newly added category 16 (美标常用钢) & grade 4140 without changing T8 */
    send_evt(DY_EVT_ENC_CLICK, 0, 1U);
    assert(dy_ui_current_screen() == DY_SCR_CAT);
    for (int k = 0; k < 14; k++) {
        send_evt(DY_EVT_ENC_DELTA, 1, 1U);
    }
    assert(sim_save_ppm("sim/screenshots/14_cat_new.ppm"));
    send_evt(DY_EVT_ENC_CLICK, 0, 1U);
    assert(dy_ui_current_screen() == DY_SCR_MAT);
    for (int k = 0; k < 4; k++) {
        send_evt(DY_EVT_ENC_DELTA, 1, 1U);
    }
    send_evt(DY_EVT_ENC_CLICK, 0, 1U);
    assert(dy_ui_current_screen() == DY_SCR_MDET);
    assert(sim_save_ppm("sim/screenshots/15_mdet_new.ppm"));
    send_evt(DY_EVT_ENC_LONG, 0, 1U);
    send_evt(DY_EVT_ENC_LONG, 0, 1U);
    send_evt(DY_EVT_ENC_LONG, 0, 1U);
    assert(dy_ui_current_screen() == DY_SCR_AUTO);

    /* Visit Manual Mode -> 06: MANUAL */
    send_evt(DY_EVT_ENC_LONG, 0, 1U); /* Back to HOME */
    assert(dy_ui_current_screen() == DY_SCR_HOME);
    send_evt(DY_EVT_ENC_DELTA, 1, 1U);
    send_evt(DY_EVT_ENC_CLICK, 0, 1U);
    assert(dy_ui_current_screen() == DY_SCR_MANUAL);
    assert(sim_save_ppm("sim/screenshots/06_manual.ppm"));

    /* Visit Settings -> 07: SET */
    send_evt(DY_EVT_ENC_LONG, 0, 1U);
    send_evt(DY_EVT_ENC_DELTA, 1, 1U);
    send_evt(DY_EVT_ENC_DELTA, 1, 1U);
    send_evt(DY_EVT_ENC_CLICK, 0, 1U);
    assert(dy_ui_current_screen() == DY_SCR_SET);
    assert(sim_save_ppm("sim/screenshots/07_settings.ppm"));

    /* Back to Auto and Start Run */
    send_evt(DY_EVT_ENC_LONG, 0, 1U);
    send_evt(DY_EVT_ENC_CLICK, 0, 1U);
    assert(dy_ui_current_screen() == DY_SCR_AUTO);
    send_evt(DY_EVT_START, 0, 1U);
    assert(dy_ui_current_screen() == DY_SCR_RUN);

    /* 08: Heating up + holding curve */
    sim_step_n_sec(900UL);
    assert(sim_save_ppm("sim/screenshots/08_run_heating.ppm"));

    /* 09: Door Open pause banner */
    sim_set_door(1U);
    sync_inputs_now();
    dy_ui_render(1U);
    assert(sim_save_ppm("sim/screenshots/09_run_door_open.ppm"));
    sim_set_door(0U);
    sync_inputs_now();

    /* 10: Pause modal */
    send_evt(DY_EVT_STOP, 0, 1U);
    assert(sim_save_ppm("sim/screenshots/10_run_pause_dlg.ppm"));
    send_evt(DY_EVT_START, 0, 1U); /* Resume */

    /* Advance until Quench Hold finishes -> 11: Wait for quench confirm */
    for (int k = 0; k < 9000 && !g_dy.wait_confirm; k++) {
        sim_step_n_sec(1UL);
    }
    assert(g_dy.wait_confirm == 1U);
    dy_ui_render(1U);
    assert(sim_save_ppm("sim/screenshots/11_run_wait_quench.ppm"));

    /* Confirm quench -> cool -> wait load -> confirm -> temper -> 12: Done */
    send_evt(DY_EVT_START, 0, 1U);
    for (int k = 0; k < 8000 && !g_dy.wait_confirm && !g_dy.done; k++) {
        sim_step_n_sec(1UL);
    }
    if (g_dy.wait_confirm) {
        send_evt(DY_EVT_START, 0, 1U);
    }
    for (int k = 0; k < 8000 && !g_dy.done; k++) {
        sim_step_n_sec(1UL);
    }
    assert(g_dy.done == 1U);
    dy_ui_render(1U);
    assert(sim_save_ppm("sim/screenshots/12_run_done.ppm"));

    /* Press START on Done -> 19: Batch Repeat Confirmation Modal */
    send_evt(DY_EVT_START, 0, 1U);
    assert(dy_ui_current_screen() == DY_SCR_RUN);
    assert(sim_save_ppm("sim/screenshots/19_repeat_confirm.ppm"));

    /* Confirm batch #2 start -> Abort back to Home -> Trigger 13: Alarm E01 */
    send_evt(DY_EVT_START, 0, 1U);
    assert(g_dy.running == 1U && g_dy.done == 0U && g_dy.batch_no == 2U);
    send_evt(DY_EVT_STOP, 0, 1U);
    send_evt(DY_EVT_ENC_DELTA, 1, 1U);
    send_evt(DY_EVT_ENC_CLICK, 0, 1U);
    assert(dy_ui_current_screen() == DY_SCR_HOME);
    sim_set_temp_c(1042.0);
    dy_ctrl_sim_sample_tc();
    dy_ctrl_sim_step_1s();
    dy_ui_render(1U);
    assert(g_dy.alarm == DY_ALARM_E01);
    assert(sim_save_ppm("sim/screenshots/13_alarm_e01.ppm"));

    /* Ack alarm -> 16: Auto Annealing mode (45钢) */
    sim_set_temp_c(25.0);
    dy_ctrl_sim_sample_tc();
    send_evt(DY_EVT_STOP, 0, 1U);
    assert(g_dy.alarm == DY_ALARM_NONE);
    assert(dy_ui_current_screen() == DY_SCR_HOME);

    g_dy.cfg.auto_cfg.mat_idx   = 3U; /* 45钢 */
    g_dy.cfg.auto_cfg.len_mm    = 60U;
    g_dy.cfg.auto_cfg.wid_mm    = 40U;
    g_dy.cfg.auto_cfg.hei_mm    = 20U;
    g_dy.cfg.auto_cfg.proc_type = DY_PROC_ANNEAL;
    dy_auto_apply_defaults(&g_dy.cfg.auto_cfg, g_dy.cfg.hrc_corr);
    dy_auto_apply_anneal_mode(&g_dy.cfg.auto_cfg, DY_ANN_ISO,
                              g_dy.cfg.anneal_cool_c, g_dy.cfg.anneal_hold_x10);
    dy_ui_set_screen_for_test(DY_SCR_AUTO, 7U); /* Highlight 退火方式=等温退火 */
    dy_ui_render(1U);
    assert(sim_save_ppm("sim/screenshots/16_auto_anneal.ppm"));

    /* Switch 45钢 back to 仅淬火 and populate 6 cyclic learning samples -> 17: Learn HRC screen */
    g_dy.cfg.auto_cfg.proc_type = DY_PROC_QUENCH_ONLY;
    dy_auto_apply_defaults(&g_dy.cfg.auto_cfg, 0);
    assert(dy_learn_record(3U, 30U, 54U, 56) == 1U);
    assert(dy_learn_record(3U, 20U, 53U, 56) == 1U);
    assert(dy_learn_record(3U, 20U, 54U, 56) == 1U);
    assert(dy_learn_record(3U, 25U, 54U, 56) == 1U);
    assert(dy_learn_record(3U, 20U, 55U, 56) == 1U);
    assert(dy_learn_record(3U, 20U, 54U, 56) == 1U);

    dy_ui_set_screen_for_test(DY_SCR_SET, 0U);
    send_evt(DY_EVT_ENC_CLICK, 0, 1U); /* Enter DY_SCR_LEARN */
    assert(dy_ui_current_screen() == DY_SCR_LEARN);
    dy_ui_render(1U);
    assert(sim_save_ppm("sim/screenshots/17_learn_hrc.ppm"));

    /* Return to Home -> 18: Home showing 45钢 learned expected HRC range & error */
    send_evt(DY_EVT_ENC_LONG, 0, 1U);
    assert(dy_ui_current_screen() == DY_SCR_SET);
    send_evt(DY_EVT_ENC_LONG, 0, 1U);
    assert(dy_ui_current_screen() == DY_SCR_HOME);
    dy_ui_render(1U);
    assert(sim_save_ppm("sim/screenshots/18_home_learned.ppm"));

    printf("SIMULATION COMPLETE: 19 screenshots generated and all workflow assertions PASSED\n");
    return 0;
}
