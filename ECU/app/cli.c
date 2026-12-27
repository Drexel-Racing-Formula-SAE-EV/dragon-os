/**
 * @file cli.c
 * @author Mahad Faisal* (2026 changes)
 * @note First version by Cole Bardin (cab572@drexel.edu)
 * @brief 
 * @version 0.1
 * @date 2023-10-19
 * 
 * @copyright Copyright (c) 2023
 * 
 */
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include "cmsis_os.h"

#include "app/cli.h"

void cli_device_init(cli_t *dev, UART_HandleTypeDef *huart)
{
	if(dev == NULL)
	{
		return;
	}
	dev->huart = huart;
	dev->c = 0u;
	dev->msg_proc = 0;
	dev->msg_valid = 0;
	dev->ret = 0;
	memset(dev->line, 0, sizeof(dev->line));
	cli_lines_init(&dev->rx, dev->line, &dev->queue[0][0], CLI_LINESZ, CLI_LINES);
}

/* Output waits here and the UART interrupt sends it, so that the command line sleeps
 * instead of waiting for every byte. Only the CLI task writes. */
#define CLI_TX_BYTES 512u
#define CLI_TX_STALL_MS 100u
static uint8_t tx_bytes[CLI_TX_BYTES];
static cli_ring_t tx = {.bytes = tx_bytes, .size = CLI_TX_BYTES, .piece = CLI_TX_BYTES};

/* In the UART interrupt, or in the CLI task with interrupts off. */
static void tx_next(cli_t *dev)
{
	const uint8_t *piece;
	const uint32_t n = cli_ring_next(&tx, &piece);
	if((n != 0u) && (HAL_UART_Transmit_IT(dev->huart, piece, (uint16_t)n) != HAL_OK)) cli_ring_refused(&tx);
}

void cli_tx_done_isr(cli_t *dev)
{
	(void)cli_ring_sent(&tx);
	tx_next(dev);
}

/* No byte left for CLI_TX_STALL_MS: give up on what waits, the next line starts clean. */
static HAL_StatusTypeDef tx_stalled(cli_t *dev)
{
	taskENTER_CRITICAL();
	(void)HAL_UART_AbortTransmit(dev->huart);
	cli_ring_clear(&tx);
	taskEXIT_CRITICAL();
	return HAL_TIMEOUT;
}

/* Sleeps until at most `left` bytes wait. */
static HAL_StatusTypeDef tx_wait(cli_t *dev, uint32_t left)
{
	uint32_t seen = tx.out;
	uint32_t since = HAL_GetTick();
	while(cli_ring_used(&tx) > left)
	{
		if(tx.out != seen)
		{
			seen = tx.out;
			since = HAL_GetTick();
		}
		if((uint32_t)(HAL_GetTick() - since) > CLI_TX_STALL_MS) return tx_stalled(dev);
		osDelay(1u);
	}
	return HAL_OK;
}

/* The scheduler is stopped (updates): send what waits, then the line, without interrupts. */
static HAL_StatusTypeDef tx_now(cli_t *dev, const char *line)
{
	HAL_StatusTypeDef ret = HAL_OK;
	if(cli_ring_used(&tx) != 0u)
	{
		taskENTER_CRITICAL();
		if(tx.sending != 0u) tx.out += tx.sending - dev->huart->TxXferCount;
		(void)HAL_UART_AbortTransmit(dev->huart);
		cli_ring_refused(&tx);
		taskEXIT_CRITICAL();
		for(; tx.out != tx.in; tx.out++)
		{
			ret |= HAL_UART_Transmit(dev->huart, &tx_bytes[tx.out % CLI_TX_BYTES], 1u, 100u);
		}
	}
	ret |= HAL_UART_Transmit(dev->huart, (uint8_t *)line, strlen(line), 100);
	ret |= HAL_UART_Transmit(dev->huart, (uint8_t *)"\r\n", 2u, 100);
	return ret;
}

HAL_StatusTypeDef cli_flush(cli_t *dev)
{
	return ((dev == NULL) || (dev->huart == NULL)) ? HAL_ERROR : tx_wait(dev, 0u);
}

int cli_printline(cli_t *dev, char *line)
{
	if((dev == NULL) || (line == NULL) || (dev->huart == NULL))
	{
		return HAL_ERROR;
	}

	if(xPortIsInsideInterrupt())
	{
		return HAL_BUSY;
	}

	if(xTaskGetSchedulerState() != taskSCHEDULER_RUNNING)
	{
		return tx_now(dev, line);
	}

	const uint32_t n = strlen(line);
	for(uint32_t i = 0u; i < (n + 2u); i++)
	{
		if(cli_ring_free(&tx) == 0u)
		{
			const HAL_StatusTypeDef ret = tx_wait(dev, CLI_TX_BYTES / 2u);
			if(ret != HAL_OK) return ret;
		}
		cli_ring_put(&tx, (uint8_t)((i < n) ? line[i] : ((i == n) ? '\r' : '\n')));
		if((cli_ring_free(&tx) == 0u) || (i == (n + 1u)))
		{
			taskENTER_CRITICAL();
			tx_next(dev);
			taskEXIT_CRITICAL();
		}
	}
	return HAL_OK;
}
