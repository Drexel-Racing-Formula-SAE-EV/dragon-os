/*
 * ecu_board.h - the hardware of the ECU board on simulated time: everything between the ECU's
 * real code (tasks, drivers, interrupt handlers, app_create) and the car around the board.
 *
 * The HAL functions that the ECU calls are the lowest level that is simulated. Serial ports,
 * the SD card, the motion sensor and the watchdog are complete here. The CAN controller is
 * shared with the car: this file keeps received messages and raises the interrupts, the car
 * has the bus and the mailboxes (can_send and so on, platform/can/can.h).
 *
 * Author: Mahad Faisal (2026)
 */
#ifndef SIM_ECU_BOARD_H
#define SIM_ECU_BOARD_H
#include <stdbool.h>
#include <stdint.h>

#include "main.h"
#include "platform/can/can.h"

/* ------------------------------------------- what the car around the board provides */

uint16_t car_adc(const ADC_HandleTypeDef *adc, uint32_t channel);   /* 0 to 4095 */
bool car_input(GPIO_TypeDef *port, uint16_t pin);                   /* level of an input pin */
void car_output(GPIO_TypeDef *port, uint16_t pin, bool high);       /* the ECU drives a pin */

/* ------------------------------------------- for the car or test program */

/* First of all: chip memory, handles, a formatted SD card. */
void ecu_board_power_on(void);
/* What main() does after the peripherals are set up. */
void ecu_board_start(void);
/* Input pins may have changed: raises their interrupts. Every millisecond is enough. */
void ecu_board_pins(void);

void ecu_board_can_started(const can_config_t *config);     /* from can_start() */
/* A message from the bus. False: no filter takes it. */
bool ecu_board_can_rx(const can_frame_t *frame);
/* What happened to a message that the ECU sent, and errors. */
void ecu_board_can_event(can_events_t events);

/* Types a line on the ECU's command line. What it prints is in ecu_board_state.cli. */
void ecu_board_type(const char *line);

typedef struct
{
    char cli[65536];                /* the newest output that fits */
    uint32_t cli_bytes;
    uint32_t dashboard_bytes;
    uint32_t can_rx[2];             /* messages into each FIFO */
    uint32_t motion_samples;        /* read by the ECU */
    uint32_t longest_feed_ms;       /* longest time between two watchdog refreshes */
    bool watchdog_on;
} ecu_board_state_t;
extern ecu_board_state_t ecu_board_state;

/* Saves the SD card as an image file. */
bool ecu_board_save_card(const char *path);
#endif
