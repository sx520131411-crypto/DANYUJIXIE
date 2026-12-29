/* ============================================================================
 * 模块名称：3.4/3.5 寸 480x320 SPI 彩屏驱动实现（Drivers/bsp_lcd.c）
 * 模块职责：
 *   - 驱动 SPI1（PA4 CS / PA5 SCK / PA7 MOSI / PB0 DC / PB1 RST / PA8 背光 PWM）
 *   - 内置 ST7796S、ILI9488、ILI9486 三款芯片的初始化指令与开窗像素发送
 * ============================================================================ */
#include "stm32g0xx_hal.h"
#include "bsp_lcd.h"
#include "bsp_pins.h"
#include "bsp_port.h"

static SPI_HandleTypeDef s_hspi1;
#if DY_LCD_BL_PWM_EN
static TIM_HandleTypeDef s_htim1;
#endif

static inline void cs_low(void)
{
    HAL_GPIO_WritePin(DY_PIN_LCD_CS_PORT, DY_PIN_LCD_CS_PIN, GPIO_PIN_RESET);
}

static inline void cs_high(void)
{
    HAL_GPIO_WritePin(DY_PIN_LCD_CS_PORT, DY_PIN_LCD_CS_PIN, GPIO_PIN_SET);
}

static inline void dc_cmd(void)
{
    HAL_GPIO_WritePin(DY_PIN_LCD_DC_PORT, DY_PIN_LCD_DC_PIN, GPIO_PIN_RESET);
}

static inline void dc_data(void)
{
    HAL_GPIO_WritePin(DY_PIN_LCD_DC_PORT, DY_PIN_LCD_DC_PIN, GPIO_PIN_SET);
}

static void lcd_spi_tx(const uint8_t *data, uint16_t len, uint32_t timeout)
{
    if (HAL_SPI_Transmit(&s_hspi1, (uint8_t *)data, len, timeout) != HAL_OK) {
        (void)HAL_SPI_DeInit(&s_hspi1);
        (void)HAL_SPI_Init(&s_hspi1);
    }
}

static void write_cmd(uint8_t cmd)
{
    dc_cmd();
    cs_low();
    lcd_spi_tx(&cmd, 1U, 100U);
    cs_high();
}

static void write_data(const uint8_t *data, uint16_t len)
{
    if (len == 0U) {
        return;
    }
    dc_data();
    cs_low();
    lcd_spi_tx(data, len, 200U);
    cs_high();
}

static void write_cmd_u8(uint8_t cmd, uint8_t d0)
{
    write_cmd(cmd);
    write_data(&d0, 1U);
}

static void lcd_hw_init_pins_and_spi(void)
{
    GPIO_InitTypeDef gi = {0};

    __HAL_RCC_SPI1_CLK_ENABLE();

    HAL_GPIO_WritePin(DY_PIN_LCD_CS_PORT, DY_PIN_LCD_CS_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(DY_PIN_LCD_DC_PORT, DY_PIN_LCD_DC_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(DY_PIN_LCD_RST_PORT, DY_PIN_LCD_RST_PIN, GPIO_PIN_SET);

    gi.Pin   = DY_PIN_LCD_CS_PIN;
    gi.Mode  = GPIO_MODE_OUTPUT_PP;
    gi.Pull  = GPIO_NOPULL;
    gi.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &gi);

#if DY_LCD_BL_PWM_EN
    {
        TIM_OC_InitTypeDef oc = {0};
        __HAL_RCC_TIM1_CLK_ENABLE();

        gi.Pin       = DY_PIN_LCD_BL_PIN;
        gi.Mode      = GPIO_MODE_AF_PP;
        gi.Pull      = GPIO_PULLDOWN;
        gi.Speed     = GPIO_SPEED_FREQ_LOW;
        gi.Alternate = GPIO_AF2_TIM1;
        HAL_GPIO_Init(DY_PIN_LCD_BL_PORT, &gi);

        /* 64 MHz / (31 + 1) = 2 MHz; Period = 99 -> 20 kHz 无频闪背光 PWM */
        s_htim1.Instance               = TIM1;
        s_htim1.Init.Prescaler         = 31U;
        s_htim1.Init.CounterMode       = TIM_COUNTERMODE_UP;
        s_htim1.Init.Period            = 99U;
        s_htim1.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
        s_htim1.Init.RepetitionCounter = 0U;
        s_htim1.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
        (void)HAL_TIM_PWM_Init(&s_htim1);

        oc.OCMode       = TIM_OCMODE_PWM1;
        oc.Pulse        = 0U;
        oc.OCPolarity   = TIM_OCPOLARITY_HIGH;
        oc.OCNPolarity  = TIM_OCNPOLARITY_HIGH;
        oc.OCFastMode   = TIM_OCFAST_DISABLE;
        oc.OCIdleState  = TIM_OCIDLESTATE_RESET;
        oc.OCNIdleState = TIM_OCNIDLESTATE_RESET;
        (void)HAL_TIM_PWM_ConfigChannel(&s_htim1, &oc, TIM_CHANNEL_1);
        (void)HAL_TIM_PWM_Start(&s_htim1, TIM_CHANNEL_1);
    }
#else
    HAL_GPIO_WritePin(DY_PIN_LCD_BL_PORT, DY_PIN_LCD_BL_PIN, GPIO_PIN_RESET);
    gi.Pin   = DY_PIN_LCD_BL_PIN;
    gi.Mode  = GPIO_MODE_OUTPUT_PP;
    gi.Pull  = GPIO_NOPULL;
    gi.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(DY_PIN_LCD_BL_PORT, &gi);
#endif

    gi.Pin       = DY_PIN_LCD_DC_PIN | DY_PIN_LCD_RST_PIN;
    gi.Mode      = GPIO_MODE_OUTPUT_PP;
    gi.Pull      = GPIO_NOPULL;
    gi.Speed     = GPIO_SPEED_FREQ_HIGH;
    gi.Alternate = 0U;
    HAL_GPIO_Init(GPIOB, &gi);

    /* SPI1 引脚 PA5(SCK), PA7(MOSI) -> AF0 */
    gi.Pin       = DY_PIN_LCD_SCK_PIN | DY_PIN_LCD_MOSI_PIN;
    gi.Mode      = GPIO_MODE_AF_PP;
    gi.Pull      = GPIO_NOPULL;
    gi.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    gi.Alternate = GPIO_AF0_SPI1;
    HAL_GPIO_Init(GPIOA, &gi);

    s_hspi1.Instance               = SPI1;
    s_hspi1.Init.Mode              = SPI_MODE_MASTER;
    s_hspi1.Init.Direction         = SPI_DIRECTION_2LINES;
    s_hspi1.Init.DataSize          = SPI_DATASIZE_8BIT;
    s_hspi1.Init.CLKPolarity       = SPI_POLARITY_LOW;
    s_hspi1.Init.CLKPhase          = SPI_PHASE_1EDGE;
    s_hspi1.Init.NSS               = SPI_NSS_SOFT;
#if (DY_LCD_SPI_PRESCALER_DIV == 2U)
    s_hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_2;
#elif (DY_LCD_SPI_PRESCALER_DIV == 8U)
    s_hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_8;
#elif (DY_LCD_SPI_PRESCALER_DIV == 16U)
    s_hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_16;
#elif (DY_LCD_SPI_PRESCALER_DIV == 32U)
    s_hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_32;
#else
    s_hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_4;
#endif
    s_hspi1.Init.FirstBit          = SPI_FIRSTBIT_MSB;
    s_hspi1.Init.TIMode            = SPI_TIMODE_DISABLE;
    s_hspi1.Init.CRCCalculation    = SPI_CRCCALCULATION_DISABLE;
    s_hspi1.Init.NSSPMode          = SPI_NSS_PULSE_DISABLE;
    (void)HAL_SPI_Init(&s_hspi1);
}

static void lcd_delay_ms(uint32_t ms)
{
    while (ms > 0UL) {
        uint32_t chunk = (ms > 50UL) ? 50UL : ms;
        dy_port_wdg_feed();
        HAL_Delay(chunk);
        dy_port_wdg_feed();
        ms -= chunk;
    }
}

void bsp_lcd_init(void)
{
    lcd_hw_init_pins_and_spi();

    /* 硬件复位 */
    HAL_GPIO_WritePin(DY_PIN_LCD_RST_PORT, DY_PIN_LCD_RST_PIN, GPIO_PIN_SET);
    lcd_delay_ms(10U);
    HAL_GPIO_WritePin(DY_PIN_LCD_RST_PORT, DY_PIN_LCD_RST_PIN, GPIO_PIN_RESET);
    lcd_delay_ms(20U);
    HAL_GPIO_WritePin(DY_PIN_LCD_RST_PORT, DY_PIN_LCD_RST_PIN, GPIO_PIN_SET);
    lcd_delay_ms(120U);

    write_cmd(0x01U); /* 软件复位 */
    lcd_delay_ms(120U);
    write_cmd(0x11U); /* 退出休眠 */
    lcd_delay_ms(120U);

#if (DY_LCD_DRIVER == DY_LCD_ST7796S)
    {
        static const uint8_t p_e8[] = { 0x40U, 0x8AU, 0x00U, 0x00U, 0x29U, 0x19U, 0xA5U, 0x33U };
        static const uint8_t p_e0[] = { 0xF0U, 0x09U, 0x0BU, 0x06U, 0x04U, 0x15U, 0x2FU, 0x54U,
                                        0x42U, 0x3CU, 0x17U, 0x14U, 0x18U, 0x1BU };
        static const uint8_t p_e1[] = { 0xF0U, 0x09U, 0x0BU, 0x06U, 0x04U, 0x03U, 0x2DU, 0x43U,
                                        0x42U, 0x3BU, 0x16U, 0x14U, 0x17U, 0x1BU };
        write_cmd_u8(0xF0U, 0xC3U);
        write_cmd_u8(0xF0U, 0x96U);
        write_cmd_u8(0x36U, DY_LCD_MADCTL);
        write_cmd_u8(0x3AU, 0x55U); /* RGB565 */
        write_cmd_u8(0xB4U, 0x01U);
        write_cmd_u8(0xB7U, 0xC6U);
        write_cmd(0xE8U); write_data(p_e8, sizeof(p_e8));
        write_cmd_u8(0xC1U, 0x06U);
        write_cmd_u8(0xC2U, 0xA7U);
        write_cmd_u8(0xC5U, 0x18U);
        write_cmd(0xE0U); write_data(p_e0, sizeof(p_e0));
        write_cmd(0xE1U); write_data(p_e1, sizeof(p_e1));
        write_cmd_u8(0xF0U, 0x3CU);
        write_cmd_u8(0xF0U, 0x69U);
    }
#elif (DY_LCD_DRIVER == DY_LCD_ILI9488)
    {
        static const uint8_t p_c0[] = { 0x17U, 0x15U };
        static const uint8_t p_c5[] = { 0x00U, 0x12U, 0x80U };
        static const uint8_t p_b1[] = { 0xA0U, 0x11U };
        static const uint8_t p_f7[] = { 0xA9U, 0x51U, 0x2CU, 0x82U };
        write_cmd(0xC0U); write_data(p_c0, sizeof(p_c0));
        write_cmd_u8(0xC1U, 0x41U);
        write_cmd(0xC5U); write_data(p_c5, sizeof(p_c5));
        write_cmd_u8(0x36U, DY_LCD_MADCTL);
        write_cmd_u8(0x3AU, 0x66U); /* ILI9488 SPI 需 18-bit RGB666 */
        write_cmd_u8(0xB0U, 0x00U);
        write_cmd(0xB1U); write_data(p_b1, sizeof(p_b1));
        write_cmd_u8(0xB4U, 0x02U);
        write_cmd_u8(0xE9U, 0x00U);
        write_cmd(0xF7U); write_data(p_f7, sizeof(p_f7));
    }
#elif (DY_LCD_DRIVER == DY_LCD_ILI9486)
    {
        static const uint8_t p_c5[] = { 0x00U, 0x18U };
        write_cmd_u8(0x36U, DY_LCD_MADCTL);
        write_cmd_u8(0x3AU, 0x55U);
        write_cmd(0xC5U); write_data(p_c5, sizeof(p_c5));
        write_cmd_u8(0xB4U, 0x02U);
    }
#endif

    write_cmd(DY_LCD_INVERT ? 0x21U : 0x20U);
    write_cmd(0x29U); /* 开启显示 */
    lcd_delay_ms(25U);
    dy_port_lcd_set_brightness(80U);
}

void dy_port_lcd_init(void)
{
    bsp_lcd_init();
}

void dy_port_lcd_set_brightness(uint8_t pct)
{
#if DY_LCD_BL_PWM_EN
    static const uint8_t BL_LUT[11] = { 0U, 6U, 12U, 20U, 30U, 42U, 55U, 68U, 80U, 90U, 100U };
    uint32_t duty;
    if (pct > 100U) {
        pct = 100U;
    }
    if (pct == 0U) {
        duty = 0UL;
    } else {
        uint8_t i = (uint8_t)(pct / 10U);
        uint8_t rem = (uint8_t)(pct % 10U);
        if (i >= 10U) {
            duty = 100UL;
        } else {
            duty = BL_LUT[i] + ((uint32_t)(BL_LUT[i + 1U] - BL_LUT[i]) * rem) / 10UL;
        }
    }
    __HAL_TIM_SET_COMPARE(&s_htim1, TIM_CHANNEL_1, duty);
#else
    HAL_GPIO_WritePin(DY_PIN_LCD_BL_PORT, DY_PIN_LCD_BL_PIN,
                      (pct > 0U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
#endif
}

void dy_port_lcd_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    uint8_t buf[4];

    buf[0] = (uint8_t)(x0 >> 8);
    buf[1] = (uint8_t)(x0 & 0xFFU);
    buf[2] = (uint8_t)(x1 >> 8);
    buf[3] = (uint8_t)(x1 & 0xFFU);
    write_cmd(0x2AU);
    write_data(buf, 4U);

    buf[0] = (uint8_t)(y0 >> 8);
    buf[1] = (uint8_t)(y0 & 0xFFU);
    buf[2] = (uint8_t)(y1 >> 8);
    buf[3] = (uint8_t)(y1 & 0xFFU);
    write_cmd(0x2BU);
    write_data(buf, 4U);

    write_cmd(0x2CU);
}

void dy_port_lcd_push_pixels(const uint16_t *rgb565, uint32_t count)
{
    uint8_t tx_buf[240];
    uint32_t pos = 0UL;

    if (!rgb565 || count == 0UL) {
        return;
    }

    dc_data();
    cs_low();

#if (DY_LCD_DRIVER == DY_LCD_ILI9488)
    while (pos < count) {
        uint32_t n = count - pos;
        uint32_t i;
        if (n > 80UL) {
            n = 80UL;
        }
        for (i = 0UL; i < n; i++) {
            uint16_t c = rgb565[pos + i];
            tx_buf[i * 3UL + 0UL] = (uint8_t)((c >> 8) & 0xF8U);
            tx_buf[i * 3UL + 1UL] = (uint8_t)((c >> 3) & 0xFCU);
            tx_buf[i * 3UL + 2UL] = (uint8_t)((c << 3) & 0xF8U);
        }
        lcd_spi_tx(tx_buf, (uint16_t)(n * 3UL), 200U);
        pos += n;
    }
#else
    while (pos < count) {
        uint32_t n = count - pos;
        uint32_t i;
        if (n > 120UL) {
            n = 120UL;
        }
        for (i = 0UL; i < n; i++) {
            uint16_t c = rgb565[pos + i];
            tx_buf[i * 2UL + 0UL] = (uint8_t)(c >> 8);
            tx_buf[i * 2UL + 1UL] = (uint8_t)(c & 0xFFU);
        }
        lcd_spi_tx(tx_buf, (uint16_t)(n * 2UL), 200U);
        pos += n;
    }
#endif

    cs_high();
}
