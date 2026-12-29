/* ============================================================================
 * 模块名称：STM32G0 内部 Flash 擦写驱动实现（Drivers/bsp_flash.c）
 * 模块职责：
 *   - 支持 3 个独立 2 KB 存储槽位（设置/快照/硬度学习），按 64 位双字(DoubleWord)写入
 *   - 擦写前逐位清除全部 FLASH_FLAG_* 标志位，并在前后喂看门狗防误复位
 * ============================================================================ */
#include "stm32g0xx_hal.h"
#include "bsp_flash.h"
#include "bsp_pins.h"
#include "bsp_port.h"
#include <string.h>

static uint8_t nvm_slot_info(uint8_t slot, uint32_t *addr, uint32_t *page)
{
    if (slot == DY_NVM_SLOT_SETTINGS) {
        *addr = DY_NVM_SETTINGS_ADDR;
        *page = DY_NVM_SETTINGS_PAGE;
        return 1U;
    }
    if (slot == DY_NVM_SLOT_SNAPSHOT) {
        *addr = DY_NVM_SNAPSHOT_ADDR;
        *page = DY_NVM_SNAPSHOT_PAGE;
        return 1U;
    }
    if (slot == DY_NVM_SLOT_LEARN) {
        *addr = DY_NVM_LEARN_ADDR;
        *page = DY_NVM_LEARN_PAGE;
        return 1U;
    }
    return 0U;
}

uint8_t dy_port_nvm_read(uint8_t slot, void *buf, uint32_t len)
{
    uint32_t addr, page;
    if (!buf || len == 0UL || len > DY_FLASH_PAGE_SIZE) {
        return 0U;
    }
    if (!nvm_slot_info(slot, &addr, &page)) {
        return 0U;
    }
    memcpy(buf, (const void *)(uintptr_t)addr, len);
    return 1U;
}

uint8_t dy_port_nvm_write(uint8_t slot, const void *buf, uint32_t len)
{
    uint32_t addr, page;
    uint32_t page_err = 0UL;
    FLASH_EraseInitTypeDef erase = {0};
    const uint8_t *src = (const uint8_t *)buf;
    uint32_t off;
    uint8_t ok = 1U;

    if (!buf || len == 0UL || len > DY_FLASH_PAGE_SIZE) {
        return 0U;
    }
    if (!nvm_slot_info(slot, &addr, &page)) {
        return 0U;
    }

    dy_port_wdg_feed();
    if (HAL_FLASH_Unlock() != HAL_OK) {
        return 0U;
    }

    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP);
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_OPERR);
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_PROGERR);
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_WRPERR);
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_PGAERR);
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_SIZERR);
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_PGSERR);
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_MISERR);
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_FASTERR);
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_OPTVERR);

    erase.TypeErase = FLASH_TYPEERASE_PAGES;
    erase.Banks     = FLASH_BANK_1;
    erase.Page      = page;
    erase.NbPages   = 1U;

    if (HAL_FLASHEx_Erase(&erase, &page_err) != HAL_OK || page_err != 0xFFFFFFFFUL) {
        (void)HAL_FLASH_Lock();
        return 0U;
    }

    for (off = 0UL; off < len; off += 8UL) {
        uint8_t  blk[8];
        uint64_t dw = 0ULL;
        uint32_t copy_n = len - off;
        if (copy_n > 8UL) {
            copy_n = 8UL;
        }
        memset(blk, 0xFF, sizeof(blk));
        memcpy(blk, src + off, copy_n);
        memcpy(&dw, blk, sizeof(dw));

        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, addr + off, dw) != HAL_OK) {
            ok = 0U;
            break;
        }
    }

    (void)HAL_FLASH_Lock();
    __DSB();
    if (ok && memcmp((const void *)(uintptr_t)addr, buf, len) != 0) {
        ok = 0U;
    }
    dy_port_wdg_feed();
    return ok;
}
