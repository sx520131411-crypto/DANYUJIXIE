/* ============================================================================
 * 模块名称：主程序入口与系统调度（App/main.c）
 * 模块职责：
 *   1. 按“芯片时钟 -> 安全关闭功率输出 -> 旋钮按键 -> 热电偶 -> 彩屏”顺序上电初始化。
 *   2. 启动硬件看门狗（2 秒超时），主循环持续完成：喂狗 -> 控制核心轮询 -> 处理按键事件 -> 刷新屏幕。
 * 上下级依赖：
 *   - 依赖 Drivers/bsp_*.h 进行底层硬件初始化
 *   - 依赖 App/app_ctrl.h 与 App/app_ui.h 运行淬火/回火/退火/自学习全流程
 * 常见修改点：
 *   - 后续如启用 PA0 电流互感器（ZHT505A）或 USART2 串口，可在此处增加对应 bsp 初始化并接入主循环
 * 安全注意：
 *   - 必须保证 bsp_heater_io_init() 最先执行，确保上电瞬间 PA6/PA9 为低电平
 * ============================================================================ */

#include "bsp_mcu.h"
#include "bsp_heater_io.h"
#include "bsp_encoder_key.h"
#include "bsp_thermocouple.h"
#include "bsp_lcd.h"
#include "app_ctrl.h"
#include "app_ui.h"

int main(void)
{
    dy_event_t evt;

    /* 1. 初始化单片机 64 MHz 主频与 GPIO 时钟 */
    bsp_mcu_init();

    /* 2. 最先确保固态继电器与主接触器处于关闭低电平 */
    bsp_heater_io_init();

    /* 3. 初始化 EC11 编码器、启停按键、炉门/急停/超温输入 */
    bsp_encoder_key_init();

    /* 4. 初始化 SPI2 双路 MAX31855 热电偶接口 */
    bsp_thermocouple_init();

    /* 5. 初始化 SPI1 3.4/3.5 寸彩屏并点亮背光 */
    bsp_lcd_init();

    /* 6. 在读取 Flash 断电恢复和首帧刷屏前开启 2 秒硬件看门狗，避免初始化卡死或误吸合失控 */
    bsp_mcu_wdg_init();

    /* 7. 初始化控制核心（读 Flash 参数与断电恢复状态）及图形界面 */
    dy_ctrl_init();
    bsp_mcu_wdg_feed();
    dy_ui_init();
    dy_ui_render(1U);
    bsp_mcu_wdg_feed();

    /* 8. 主循环 */
    while (1) {
        bsp_mcu_wdg_feed();
        dy_ctrl_poll();

        while (dy_ctrl_pop_event(&evt)) {
            dy_ui_handle_event(&evt);
        }

        dy_ui_render(0U);
    }
}
