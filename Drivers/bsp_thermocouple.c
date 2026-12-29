/* ============================================================================
 * 模块名称：双路 MAX31855 K 型热电偶测温驱动实现（Drivers/bsp_thermocouple.c）
 * 模块职责：
 *   - 初始化 SPI2 为 Mode 0 只接收主机（~2 MHz），每次读取 4 字节 MSB 帧交由上层解码
 * ============================================================================ */
#include "stm32g0xx_hal.h"
#include "bsp_thermocouple.h"
#include "bsp_pins.h"
#include "bsp_port.h"

static SPI_HandleTypeDef s_hspi2;

void bsp_thermocouple_init(void)
{
    GPIO_InitTypeDef gi = {0};

    __HAL_RCC_SPI2_CLK_ENABLE();

    /* 片选默认拉高（未选中） */
    HAL_GPIO_WritePin(DY_PIN_TC1_CS_PORT, DY_PIN_TC1_CS_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(DY_PIN_TC2_CS_PORT, DY_PIN_TC2_CS_PIN, GPIO_PIN_SET);

    gi.Pin   = DY_PIN_TC1_CS_PIN | DY_PIN_TC2_CS_PIN;
    gi.Mode  = GPIO_MODE_OUTPUT_PP;
    gi.Pull  = GPIO_NOPULL;
    gi.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOB, &gi);

    /* SPI2 引脚 PB13(SCK 无上下拉), PB14(MISO 内部上拉: 防止未焊 TC2 或芯片掉电时浮空采到伪温度) -> AF0 */
    gi.Pin       = DY_PIN_TC_SCK_PIN;
    gi.Mode      = GPIO_MODE_AF_PP;
    gi.Pull      = GPIO_NOPULL;
    gi.Speed     = GPIO_SPEED_FREQ_MEDIUM;
    gi.Alternate = GPIO_AF0_SPI2;
    HAL_GPIO_Init(GPIOB, &gi);

    gi.Pin       = DY_PIN_TC_MISO_PIN;
    gi.Mode      = GPIO_MODE_AF_PP;
    gi.Pull      = GPIO_PULLUP;
    gi.Speed     = GPIO_SPEED_FREQ_MEDIUM;
    gi.Alternate = GPIO_AF0_SPI2;
    HAL_GPIO_Init(GPIOB, &gi);

    /* Mode 0, 64 MHz / 32 = 2 MHz */
    s_hspi2.Instance               = SPI2;
    s_hspi2.Init.Mode              = SPI_MODE_MASTER;
    s_hspi2.Init.Direction         = SPI_DIRECTION_2LINES;
    s_hspi2.Init.DataSize          = SPI_DATASIZE_8BIT;
    s_hspi2.Init.CLKPolarity       = SPI_POLARITY_LOW;
    s_hspi2.Init.CLKPhase          = SPI_PHASE_1EDGE;
    s_hspi2.Init.NSS               = SPI_NSS_SOFT;
    s_hspi2.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_32;
    s_hspi2.Init.FirstBit          = SPI_FIRSTBIT_MSB;
    s_hspi2.Init.TIMode            = SPI_TIMODE_DISABLE;
    s_hspi2.Init.CRCCalculation    = SPI_CRCCALCULATION_DISABLE;
    s_hspi2.Init.NSSPMode          = SPI_NSS_PULSE_DISABLE;
    (void)HAL_SPI_Init(&s_hspi2);
}

uint8_t dy_port_tc_read_raw(uint8_t ch, uint32_t *raw_out)
{
    uint8_t rx[4] = { 0xFFU, 0xFFU, 0xFFU, 0xFFU };
    uint8_t tx[4] = { 0U, 0U, 0U, 0U };
    GPIO_TypeDef *port = (ch == 0U) ? DY_PIN_TC1_CS_PORT : DY_PIN_TC2_CS_PORT;
    uint16_t pin       = (ch == 0U) ? DY_PIN_TC1_CS_PIN  : DY_PIN_TC2_CS_PIN;
    HAL_StatusTypeDef st;

    if (!raw_out) {
        return 0U;
    }

    HAL_GPIO_WritePin(port, pin, GPIO_PIN_RESET);
    st = HAL_SPI_TransmitReceive(&s_hspi2, tx, rx, 4U, 20U);
    HAL_GPIO_WritePin(port, pin, GPIO_PIN_SET);

    if (st != HAL_OK) {
        (void)HAL_SPI_DeInit(&s_hspi2);
        (void)HAL_SPI_Init(&s_hspi2);
        return 0U;
    }

    *raw_out = ((uint32_t)rx[0] << 24) | ((uint32_t)rx[1] << 16) |
               ((uint32_t)rx[2] << 8)  | (uint32_t)rx[3];
    return 1U;
}
