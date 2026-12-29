#ifndef BSP_SIM_H
#define BSP_SIM_H

/* ============================================================================
 * 模块名称：PC 端电脑仿真硬件桩接口（sim/bsp_sim.h）
 * 模块职责：提供虚拟 480x320 RGB565 显存、热力学炉膛模型与 3 槽位虚拟 Flash，供无硬件界面验证
 * ============================================================================ */

#include <stdint.h>

void    sim_set_ms(uint32_t ms);
void    sim_advance_ms(uint32_t delta_ms);
void    sim_set_temp_c(double temp_c);
double  sim_get_temp_c(void);
void    sim_set_door(uint8_t open);
void    sim_set_tc_fault(uint8_t fault);
void    sim_set_estop(uint8_t on);
void    sim_set_ovp(uint8_t on);
void    sim_set_heater_fail(uint8_t fail);
void    sim_step_plant_1s(uint16_t out_permille);
uint8_t sim_save_ppm(const char *path);

#endif /* BSP_SIM_H */
