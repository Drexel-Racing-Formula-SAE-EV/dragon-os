/*
 * board.c
 *
 *  Created on: Jan 29, 2024
 *      Author: Mahad Faisal* (current implementation, 2026)
 *      First version by: Cole Bardin
 */

#include "app/board.h"
#include "config/ams_build_profile.h"

#include "main.h"
#include "drivers/charger.h"
#include "platform/health/chip_supply.h"

extern TIM_HandleTypeDef htim2;
extern TIM_HandleTypeDef htim3;
extern TIM_HandleTypeDef htim4;
extern TIM_HandleTypeDef htim5;

/* Asked for something that is not a number, a fan goes off. */
#define FAN_MAX 3360u
static const pwm_pin_t FAN_PINS[NFANS] =
{
	{ &htim3, TIM_CHANNEL_2, FAN_MAX, PWM_OFF },
	{ &htim3, TIM_CHANNEL_4, FAN_MAX, PWM_OFF },
	{ &htim4, TIM_CHANNEL_3, FAN_MAX, PWM_OFF },
	{ &htim4, TIM_CHANNEL_4, FAN_MAX, PWM_OFF },
	{ &htim5, TIM_CHANNEL_1, FAN_MAX, PWM_OFF },
	{ &htim5, TIM_CHANNEL_2, FAN_MAX, PWM_OFF },
};

/* TIM2 is configured in PWM-input/reset mode: CH1 captures the period and CH2
 * captures high time.  TIM5 belongs to fan outputs and must not be used for
 * IMD capture. */
static const pulse_in_pin_t IMD_PULSE = { &htim2, TIM_CHANNEL_1, TIM_CHANNEL_2, AMS_IMD_CAPTURE_TIMEOUT_MS };
/* Rechecked net path: C_SNS_L=PC0/ADC2_IN10/50A, C_SNS_H=PA3/ADC1_IN3/800A. */
#define CUR_SEN_CH_L ADC_CHANNEL_10
#define CUR_SEN_CH_H ADC_CHANNEL_3

static uint32_t board_apb1_timer_clock_hz(void)
{
	RCC_ClkInitTypeDef clocks = {0};
	uint32_t flash_latency = 0u;
	uint32_t timer_clock = HAL_RCC_GetPCLK1Freq();

	HAL_RCC_GetClockConfig(&clocks, &flash_latency);
	if(clocks.APB1CLKDivider != RCC_HCLK_DIV1)
	{
		timer_clock *= 2u;
	}
	return timer_clock;
}

void board_init(board_t *board)
{
    if(board == NULL)
    {
        return;
    }

	stm32f767z_init(&board->stm32f767z);

	if(AMS_ENABLE_FAN_TASK)
	{
		for(uint8_t i = 0u; i < NFANS; i++)
		{
			(void)pwm_start(&board->fans[i], &FAN_PINS[i]);
		}
	}


    /* CAN hardware starts in canbus_task_fn after FreeRTOS starts. */
	charger_init(&board->charger, &board->canbus);
	if(AMS_ENABLE_CLI) cli_device_init(&board->cli, board->stm32f767z.huart3);
	if(AMS_VEHICLE_60S) chip_supply_init();
	current_sensor_init(&board->current_sensor,
						board->stm32f767z.hadc2,
						board->stm32f767z.hadc1,
						CUR_SEN_CH_L,
						CUR_SEN_CH_H
					   );

	if(AMS_ENABLE_IMD)
	{
		imd_init(&board->imd, &IMD_PULSE, board_apb1_timer_clock_hz(),
		         IMD_STAT_GPIO_Port, IMD_STAT_Pin);
	}

	return;
}
