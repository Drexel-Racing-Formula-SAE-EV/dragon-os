/**
 * @file cli.h
 * @author Mahad Faisal* (2026 changes)
 * @note First version by Cole Bardin (cab572@drexel.edu)
 * @brief 
 * @version 0.1
 * @date 2023-10-19
 * 
 * @copyright Copyright (c) 2023
 * 
 */

#ifndef __CLI_H_
#define __CLI_H_

#include <stdint.h>
#include <stdbool.h>

#include "stm32f7xx_hal.h"
#include "platform/cli/cli_core.h"

#define CLI_LINESZ 256
#define MAXTOKS (CLI_LINESZ / 2)

#define CLI_LINES 4u	/* that can wait while a command runs */

typedef struct {
	volatile uint8_t c;		/* the byte that the UART receives now */
	UART_HandleTypeDef *huart;
	cli_lines_t rx;
	char line[CLI_LINESZ];
	char queue[CLI_LINES][CLI_LINESZ];
	unsigned int msg_proc;
	unsigned int msg_valid;
	HAL_StatusTypeDef ret;
} cli_t;

void cli_device_init(cli_t *dev, UART_HandleTypeDef *huart);
/* CLI task only. Waits asleep while the output is full; an update may also call it with
 * the scheduler stopped. */
int cli_printline(cli_t *dev, char *line);
/* Until everything is on the wire, for a restart right after it. */
HAL_StatusTypeDef cli_flush(cli_t *dev);
void cli_tx_done_isr(cli_t *dev);

#endif
