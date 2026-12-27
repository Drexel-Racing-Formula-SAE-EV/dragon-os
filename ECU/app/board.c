/**
 * @file board.c
 * @author Mahad Faisal* (current implementation, 2026)
 * @note First version by Cole Bardin (cab572@drexel.edu)
 * @brief 
 * @version 0.1
 * @date 2023-04-24
 * 
 * @copyright Copyright (c) 2023
 * 
 */

#include "app/board.h"
#include "config/ecu_config.h"
#include "main.h"
#include <stddef.h>
#include "platform/health/chip_supply.h"

extern TIM_HandleTypeDef htim3;
extern TIM_HandleTypeDef htim4;
extern TIM_HandleTypeDef htim5;

/* Asked for something that is not a number, both keep what they were doing. */
static const pwm_pin_t COOL_PUMP = { &htim4, TIM_CHANNEL_3, 59999u, PWM_KEEP };
static const pwm_pin_t SSA = { &htim3, TIM_CHANNEL_4, 65535u, PWM_KEEP };
static const pulse_in_pin_t COOL_FLOW = { &htim5, TIM_CHANNEL_1, TIM_CHANNEL_2, 1000u };

void board_init(board_t *dev)
{
	if(dev == NULL)
	{
		return;
	}
	stm32f767_init(&dev->stm32f767);
	chip_supply_init();

	poten_init(&dev->apps1, APPS1_0, APPS1_100, dev->stm32f767.hadc1);
	poten_init(&dev->apps2, APPS2_0, APPS2_100, dev->stm32f767.hadc2);
	pressure_sensor_init(&dev->bse1, BSE1_MIN, BSE1_MAX, dev->stm32f767.hadc3, BSE1_ADC_CH);
	pressure_sensor_init(&dev->bse2, BSE2_MIN, BSE2_MAX, dev->stm32f767.hadc3, BSE2_ADC_CH);
	dev->cool_flow = (pulse_in_t){0};
	/* Not fitted: the pin floats, so its capture interrupt stays off. */
	if(ECU_COOLANT_FLOW_SENSOR_REQUIRED) (void)pulse_in_start(&dev->cool_flow, &COOL_FLOW, 108000000u);
	(void)pwm_start(&dev->cool_pump, &COOL_PUMP);
	ams_init(&dev->ams);
	cm200_init(&dev->cm200);
	canbus_device_init(&dev->canbus, dev->stm32f767.hcan1, &dev->stm32f767.can1_txheader);
	cli_device_init(&dev->cli, dev->stm32f767.huart3);
	(void)pwm_start(&dev->ssa, &SSA);
	board_accelerometer_init(dev);

	dashboard_init(&dev->dashboard, dev->stm32f767.huart7);
}

void board_accelerometer_init(board_t *dev)
{
	mpu6050_config_t mpu6050_conf = {0};
	mpu6050_conf.addr_7bit = MPU6050_ADDR1;
	mpu6050_conf.sample_rate_divisor = 9;	/* 1 kHz / (1 + 9): a sample every MPU6050_SAMPLE_MS */
	mpu6050_conf.external_sync = EXT_SYNC_DISABLE;
	mpu6050_conf.lowpass_filter = DLPF_44HZ_BW;
	mpu6050_conf.gyro_scale = FS_SEL_250;
	mpu6050_conf.acc_scale = AFS_SEL_2;
	mpu6050_conf.clock = CLKSEL_INT_8MHZ;
	mpu6050_init(&dev->mpu6050, &mpu6050_conf, dev->stm32f767.hi2c2);
}
