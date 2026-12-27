/* board_init_integration_test.c. Author: Mahad Faisal* (2026) */
#include "support/fake_hal.h"
#include "app/app.h"
#include "platform/host_tests/can/bus.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int failures;
#define EXPECT_TRUE(x) do { if(!(x)){printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#x);failures++;}}while(0)
#define EXPECT_EQ_U32(a,e) do{uint32_t aa=(uint32_t)(a),ee=(uint32_t)(e);if(aa!=ee){printf("FAIL %s:%d: %s=%lu expected=%lu\n",__FILE__,__LINE__,#a,(unsigned long)aa,(unsigned long)ee);failures++;}}while(0)

static ADC_HandleTypeDef adc1, adc2, adc3;
static I2C_HandleTypeDef i2c2;
static RTC_HandleTypeDef rtc;
static SPI_HandleTypeDef spi6;
TIM_HandleTypeDef htim3 = {.Instance=&host_tim3};
TIM_HandleTypeDef htim4 = {.Instance=&host_tim4};
TIM_HandleTypeDef htim5 = {.Instance=&host_tim5};
static UART_HandleTypeDef uart3, uart7;

void chip_supply_init(void) { }
void stm32f767_init(stm32f767_t *dev)
{
    if(dev == NULL) return;
    memset(dev, 0, sizeof(*dev));
    dev->hadc1 = &adc1;
    dev->hadc2 = &adc2;
    dev->hadc3 = &adc3;
    dev->hi2c2 = &i2c2;
    dev->hrtc = &rtc;
    dev->hspi6 = &spi6;
    dev->htim3 = &htim3;
    dev->htim4 = &htim4;
    dev->htim5 = &htim5;
    dev->huart3 = &uart3;
    dev->huart7 = &uart7;
    dev->initialized = true;
}

static void test_board_init_wires_every_device(void)
{
    board_t board;
    host_hal_reset();
    bus_reset();
    memset(&board, 0xA5, sizeof(board));
    board_init(&board);

    EXPECT_TRUE(board.stm32f767.initialized);
    EXPECT_TRUE(board.apps1.handle == &adc1);
    EXPECT_TRUE(board.apps2.handle == &adc2);
    EXPECT_EQ_U32(board.apps1.count, 0u);
    EXPECT_EQ_U32(board.apps2.count, 0u);
    EXPECT_EQ_U32(board.apps1.min, APPS1_0);
    EXPECT_EQ_U32(board.apps1.max, APPS1_100);
    EXPECT_EQ_U32(board.apps2.min, APPS2_0);
    EXPECT_EQ_U32(board.apps2.max, APPS2_100);

    EXPECT_TRUE(board.bse1.handle == &adc3);
    EXPECT_TRUE(board.bse2.handle == &adc3);
    EXPECT_EQ_U32(board.bse1.channel, BSE1_ADC_CH);
    EXPECT_EQ_U32(board.bse2.channel, BSE2_ADC_CH);

#if ECU_COOLANT_FLOW_SENSOR_REQUIRED
    EXPECT_TRUE(board.cool_flow.started);
    EXPECT_TRUE(board.cool_flow.pin->timer == &htim5);
    EXPECT_EQ_U32(board.cool_flow.clock_hz, 108000000u);
    EXPECT_EQ_U32(board.cool_flow.pin->high_channel, TIM_CHANNEL_2);
    EXPECT_EQ_U32(board.cool_flow.pin->period_channel, TIM_CHANNEL_1);
    EXPECT_EQ_U32(board.cool_flow.pin->timeout_ms, 1000u);
#else
    EXPECT_TRUE(!board.cool_flow.started);
#endif
    EXPECT_EQ_U32(pulse_in_read(&board.cool_flow, 0u).state, PULSE_NONE);
    EXPECT_EQ_U32(host_hal.tim_ic_it_calls, ECU_COOLANT_FLOW_SENSOR_REQUIRED ? 1u : 0u);

    /* The right pin moves, over the full range, and keeps its value for a number that is none. */
    EXPECT_EQ_U32(host_tim4.CCR3, 0u);
    EXPECT_EQ_U32(host_tim3.CCR4, 0u);
    EXPECT_TRUE(pwm_set(&board.cool_pump, 100.0f) == HAL_OK);
    EXPECT_EQ_U32(host_tim4.CCR3, 59999u);
    EXPECT_TRUE(pwm_set(&board.cool_pump, NAN) != HAL_OK);
    EXPECT_EQ_U32(host_tim4.CCR3, 59999u);
    EXPECT_EQ_U32(host_tim3.CCR4, 0u);
    EXPECT_TRUE(pwm_set(&board.ssa, 100.0f) == HAL_OK);
    EXPECT_EQ_U32(host_tim3.CCR4, 65535u);
    EXPECT_EQ_U32(host_hal.tim_pwm_calls, 2u);

    EXPECT_EQ_U32(board.canbus.kbps, DER26_CAN_BITRATE_KBPS);
    EXPECT_TRUE(board.canbus.tx_queue != NULL);
    EXPECT_TRUE(!board.canbus.started);
    EXPECT_TRUE(!board.canbus.filters_configured);
    EXPECT_EQ_U32(can_state(), CAN_JOINING);
    EXPECT_TRUE(board.cli.huart == &uart3);
    EXPECT_TRUE(board.dashboard.huart == &uart7);
    EXPECT_TRUE(board.mpu6050.hi2c == &i2c2);
    EXPECT_EQ_U32(board.mpu6050.addr_7bit, MPU6050_ADDR1);
    EXPECT_EQ_U32(host_hal.i2c_write_count, 5u);

    EXPECT_EQ_U32(board.ams.rx_count, 0u);
    EXPECT_EQ_U32(board.cm200.rx_count, 0u);
    EXPECT_EQ_U32(board.cm200.bad_rx_count, 0u);
}

static void test_board_init_null_and_failed_can_start(void)
{
    board_init(NULL);
    board_t board;
    host_hal_reset();
    bus_reset();
    bus_blocked(true);
    memset(&board, 0, sizeof(board));
    board_init(&board);
    EXPECT_TRUE(!board.canbus.started);

    EXPECT_TRUE(!canbus_start(&board.canbus));
    EXPECT_TRUE(board.canbus.filters_configured);
    EXPECT_TRUE(!board.canbus.started);
    EXPECT_EQ_U32(can_state(), CAN_JOINING);

    bus_blocked(false);
    EXPECT_TRUE(canbus_start(&board.canbus));
    EXPECT_TRUE(board.canbus.started);
    EXPECT_EQ_U32(can_state(), CAN_ON_BUS);
}

int main(void)
{
    test_board_init_wires_every_device();
    if(failures == 0) printf("PASS board init wires every device\n");
    int before = failures;
    test_board_init_null_and_failed_can_start();
    if(failures == before) printf("PASS deferred CAN start failure and retry\n");
    if(failures != 0)
    {
        printf("BOARD INTEGRATION TEST FAILED: %d failure(s)\n", failures);
        return 1;
    }
    printf("ALL BOARD INTEGRATION TESTS PASSED\n");
    return 0;
}
