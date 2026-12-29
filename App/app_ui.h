#ifndef APP_UI_H
#define APP_UI_H

/* ============================================================================
 * 模块名称：Sinumerik 风格 9 页面人机界面模块（App/app_ui.h）
 * 模块职责：
 *   1. 管理 9 个界面页面（主界面、自动、手动、设置、类别、牌号、明细、运行、硬度学习）。
 *   2. 响应旋转编码器、启动/停止键事件，驱动增量脏区域刷新，减少屏幕闪烁。
 * 常见修改点：
 *   - 增删菜单行或调整范围/步进：修改 App/app_ui.c 中的 build_menu()
 *   - 调整主界面卡片/预览曲线排布：修改 draw_home() / draw_summary_panel() / draw_learn_panel()
 * ============================================================================ */

#include <stdint.h>
#include "app_ctrl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    DY_SCR_HOME = 0,
    DY_SCR_AUTO,
    DY_SCR_MANUAL,
    DY_SCR_SET,
    DY_SCR_CAT,
    DY_SCR_MAT,
    DY_SCR_MDET,
    DY_SCR_RUN,
    DY_SCR_LEARN
} dy_screen_t;

void dy_ui_init(void);
void dy_ui_handle_event(const dy_event_t *evt);
void dy_ui_render(uint8_t force_full);

/* Inspection helpers for testing/simulation */
dy_screen_t dy_ui_current_screen(void);
void        dy_ui_set_screen_for_test(dy_screen_t scr, uint8_t cur);

#ifdef __cplusplus
}
#endif

#endif /* APP_UI_H */
