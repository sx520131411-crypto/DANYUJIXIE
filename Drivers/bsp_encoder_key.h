#ifndef BSP_ENCODER_KEY_H
#define BSP_ENCODER_KEY_H

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * 模块名称：EC11 编码器与安全开关量输入驱动接口（Drivers/bsp_encoder_key.h）
 * 模块职责：
 *   - 使用 TIM3 硬件正交解码读取 PB4/PB5 旋转增量（带数字滤波抗抖动）
 *   - 采集编码器按键 PB3、启动 PB6、停止 PB7、炉门 PB10、急停 PC7、超温 PB15 状态
 * ============================================================================ */

void bsp_encoder_key_init(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_ENCODER_KEY_H */
