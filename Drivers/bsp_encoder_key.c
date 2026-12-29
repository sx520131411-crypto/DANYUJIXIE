/* ============================================================================
 * 模块名称：EC11 编码器与安全联锁开关量驱动实现（Drivers/bsp_encoder_key.c）
 * 模块职责：
 *   - 编码器每格脉冲数在 bsp_pins.h 中按 DY_ENC_COUNTS_PER_DETENT（2 或 4）配置
 *   - 安全输入有效电平可按常闭/光耦极性在 bsp_pins.h 中独立调整
 * ============================================================================ */
#include "stm32g0xx_hal.h"
#include "bsp_encoder_key.h"
#include "bsp_pins.h"
#include "bsp_port.h"

static TIM_HandleTypeDef s_htim3;
static uint16_t s_enc_last_cnt = 0U;
static int32_t  s_enc_rem      = 0;

void bsp_encoder_key_init(void)
{
    GPIO_InitTypeDef gi = {0};
    TIM_Encoder_InitTypeDef enc = {0};

    __HAL_RCC_TIM3_CLK_ENABLE();

    /* 开关量输入（内部上拉）：PB3 编码器按下、PB6 启动、PB7 停止、PB10 炉门、PB15 超温反馈 */
    gi.Pin  = DY_PIN_ENC_SW_PIN | DY_PIN_BTN_START_PIN | DY_PIN_BTN_STOP_PIN |
              DY_PIN_DOOR_PIN | DY_PIN_OVP_PIN;
    gi.Mode = GPIO_MODE_INPUT;
    gi.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOB, &gi);

    /* PC7 急停反馈（内部上拉） */
    gi.Pin  = DY_PIN_ESTOP_PIN;
    gi.Mode = GPIO_MODE_INPUT;
    gi.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOC, &gi);

    /* TIM3 编码器引脚 PB4(CH1) / PB5(CH2) -> AF1 */
    gi.Pin       = DY_PIN_ENC_A_PIN | DY_PIN_ENC_B_PIN;
    gi.Mode      = GPIO_MODE_AF_PP;
    gi.Pull      = GPIO_PULLUP;
    gi.Speed     = GPIO_SPEED_FREQ_LOW;
    gi.Alternate = GPIO_AF1_TIM3;
    HAL_GPIO_Init(GPIOB, &gi);

    s_htim3.Instance               = TIM3;
    s_htim3.Init.Prescaler         = 0U;
    s_htim3.Init.CounterMode       = TIM_COUNTERMODE_UP;
    s_htim3.Init.Period            = 65535U;
    s_htim3.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    s_htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;

    enc.EncoderMode  = TIM_ENCODERMODE_TI12;
    enc.IC1Polarity  = TIM_ICPOLARITY_RISING;
    enc.IC1Selection = TIM_ICSELECTION_DIRECTTI;
    enc.IC1Prescaler = TIM_ICPSC_DIV1;
    enc.IC1Filter    = 10U; /* 硬件消抖滤波 */
    enc.IC2Polarity  = TIM_ICPOLARITY_RISING;
    enc.IC2Selection = TIM_ICSELECTION_DIRECTTI;
    enc.IC2Prescaler = TIM_ICPSC_DIV1;
    enc.IC2Filter    = 10U;
    (void)HAL_TIM_Encoder_Init(&s_htim3, &enc);
    (void)HAL_TIM_Encoder_Start(&s_htim3, TIM_CHANNEL_ALL);
    s_enc_last_cnt = (uint16_t)__HAL_TIM_GET_COUNTER(&s_htim3);
}

int16_t dy_port_enc_get_delta(void)
{
    uint16_t now = (uint16_t)__HAL_TIM_GET_COUNTER(&s_htim3);
    int16_t diff = (int16_t)(now - s_enc_last_cnt);
    int16_t detents;

    s_enc_last_cnt = now;
    s_enc_rem += (int32_t)diff;
    detents = (int16_t)(s_enc_rem / DY_ENC_COUNTS_PER_DETENT);
    s_enc_rem %= DY_ENC_COUNTS_PER_DETENT;
    return detents;
}

void dy_port_read_inputs(dy_raw_inputs_t *in)
{
    if (!in) {
        return;
    }
    in->enc_sw    = (HAL_GPIO_ReadPin(DY_PIN_ENC_SW_PORT, DY_PIN_ENC_SW_PIN) == GPIO_PIN_RESET) ? 1U : 0U;
    in->btn_start = (HAL_GPIO_ReadPin(DY_PIN_BTN_START_PORT, DY_PIN_BTN_START_PIN) == GPIO_PIN_RESET) ? 1U : 0U;
    in->btn_stop  = (HAL_GPIO_ReadPin(DY_PIN_BTN_STOP_PORT, DY_PIN_BTN_STOP_PIN) == GPIO_PIN_RESET) ? 1U : 0U;
    in->door_open = ((uint8_t)HAL_GPIO_ReadPin(DY_PIN_DOOR_PORT, DY_PIN_DOOR_PIN) == DY_DOOR_OPEN_LEVEL) ? 1U : 0U;
    in->estop     = ((uint8_t)HAL_GPIO_ReadPin(DY_PIN_ESTOP_PORT, DY_PIN_ESTOP_PIN) == DY_ESTOP_ACTIVE_LEVEL) ? 1U : 0U;
    in->ovp       = ((uint8_t)HAL_GPIO_ReadPin(DY_PIN_OVP_PORT, DY_PIN_OVP_PIN) == DY_OVP_ACTIVE_LEVEL) ? 1U : 0U;
}
