#ifndef BSP_THERMOCOUPLE_H
#define BSP_THERMOCOUPLE_H

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * 模块名称：双路 K 型热电偶测温驱动接口（Drivers/bsp_thermocouple.h）
 * 模块职责：
 *   - 通过 SPI2（PB13 SCK / PB14 MISO）分时片选 PB12(主控温)、PB11(独立监视)
 *   - 读取 MAX31855KASA+T 原始 32 位冷端补偿数据与开路/短路故障状态
 * 硬件注意：MAX31855 仅支持 3.3V 供电，需配非接地型（绝缘型）K 型热电偶！
 * ============================================================================ */

void bsp_thermocouple_init(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_THERMOCOUPLE_H */
