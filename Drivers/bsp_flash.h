#ifndef BSP_FLASH_H
#define BSP_FLASH_H

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * 模块名称：内部 Flash 掉电存储驱动（Drivers/bsp_flash.h）
 * 模块职责：
 *   - 管理芯片顶部 6 KB（共 3 页）独立掉电存储区，供 dy_port_nvm_read/write 调用：
 *     Slot 0 (Page 62, 0x0801F000): 系统参数设置 (dy_settings_t)
 *     Slot 1 (Page 63, 0x0801F800): 断电恢复运行快照 (dy_snapshot_t)
 *     Slot 2 (Page 61, 0x0801E800): 实测硬度循环自学习数据库 (dy_learn_store_t)
 * 注意事项：
 *   - 与 STM32G070CBTX_FLASH.ld 中的 LENGTH = 122K 严格对应，避免代码区踩踏数据区
 * ============================================================================ */

#ifdef __cplusplus
}
#endif

#endif /* BSP_FLASH_H */
