#ifndef BSP_PORT_H
#define BSP_PORT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * 模块名称：硬件抽象层统一接口（Drivers/bsp_port.h）
 * 模块职责：
 *   - 作为 App 层与底层硬件之间的唯一桥梁：上层逻辑代码只调用本文件声明的 dy_port_*
 *   - 烧录板子时由 Drivers/bsp_*.c 实现；电脑端仿真时由 sim/bsp_sim.c 实现
 *   - 规定了 3 个 Flash 掉电存储槽位：Slot0=系统参数，Slot1=断点快照，Slot2=硬度自学习
 * ============================================================================ */

typedef struct {
    uint8_t enc_sw;    /* 1 = 编码器按下 */
    uint8_t btn_start; /* 1 = 启动键按下 */
    uint8_t btn_stop;  /* 1 = 停止键按下 */
    uint8_t door_open; /* 1 = 炉门打开 */
    uint8_t estop;     /* 1 = 急停按下 */
    uint8_t ovp;       /* 1 = 独立超温保护动作 */
} dy_raw_inputs_t;

#define DY_NVM_SLOT_SETTINGS  0U
#define DY_NVM_SLOT_SNAPSHOT  1U
#define DY_NVM_SLOT_LEARN     2U

/* 系统节拍与延时 */
uint32_t dy_port_millis(void);
void     dy_port_delay_ms(uint32_t ms);

/* 3.4/3.5 寸 480x320 SPI 屏幕 */
void dy_port_lcd_init(void);
void dy_port_lcd_set_brightness(uint8_t pct); /* 0=熄灭, 1~100=PWM 亮度百分比 */
void dy_port_lcd_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
void dy_port_lcd_push_pixels(const uint16_t *rgb565, uint32_t count);

/* MAX31855 热电偶原始帧读取（ch=0 主控温，ch=1 监视） */
uint8_t dy_port_tc_read_raw(uint8_t ch, uint32_t *raw_out);

/* 编码器与开关量输入 */
int16_t dy_port_enc_get_delta(void);
void    dy_port_read_inputs(dy_raw_inputs_t *in);

/* 功率与指示输出（set_ssr 与 set_contactor 须支持中断内安全调用） */
void dy_port_set_ssr(uint8_t on);
void dy_port_set_contactor(uint8_t on);
void dy_port_set_lamps(uint8_t green, uint8_t yellow, uint8_t red);
void dy_port_set_buzzer_tone(uint16_t freq_hz, uint8_t vol_pct); /* freq=0 或 vol=0 静音 */

/* Flash 掉电保存 */
uint8_t dy_port_nvm_read(uint8_t slot, void *buf, uint32_t len);
uint8_t dy_port_nvm_write(uint8_t slot, const void *buf, uint32_t len);

/* 独立看门狗 */
void dy_port_wdg_init(void);
void dy_port_wdg_feed(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_PORT_H */
