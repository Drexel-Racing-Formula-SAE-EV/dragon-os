/**
 * @file cli.c
 * @author Mahad Faisal* (current implementation, 2026)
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
#if defined(AMS_CAN_BOOT) && AMS_CAN_BOOT
#include "app/update/can_dfu_app.h"
#endif

#if AMS_CLI_UART_DMA
#include "app/cli_uart_dma.inc"
#endif

#define CLI_TX_STALL_MS 250u
#define CLI_TX_ENQUEUE_MS 50u

static uint32_t cli_lock(void)
{
#if defined(AMS_HOST_TEST) && AMS_HOST_TEST
    return 0u;
#else
    return portSET_INTERRUPT_MASK_FROM_ISR();
#endif
}
static void cli_unlock(uint32_t mask)
{
#if defined(AMS_HOST_TEST) && AMS_HOST_TEST
    (void)mask;
#else
    portCLEAR_INTERRUPT_MASK_FROM_ISR(mask);
#endif
}
static void cli_tx_kick(cli_device_t *d)
{
    if(d->tx_discard_pending && d->tx.sending==0u)
    {
        cli_ring_clear(&d->tx);d->tx_discard_pending=false;
        d->tx_start_blocked=false;
    }
    const uint8_t *piece;
    const uint16_t n=(uint16_t)cli_ring_next(&d->tx,&piece);
    if(n==0u)return;
#if AMS_CLI_UART_DMA
    if(cli_dma_tx_start(d,piece,n)!=HAL_OK)
#else
    if(HAL_UART_Transmit_IT(d->huart,piece,n)!=HAL_OK)
#endif
    {
        cli_ring_refused(&d->tx);
        d->tx_errors++;
        if(!d->tx_start_blocked)
        {
            d->tx_start_blocked=true;
            d->tx_start_blocked_tick=osKernelGetTickCount();
        }
    }
    else
    {
        d->tx_start_blocked=false;
        d->tx_start_tick=osKernelGetTickCount();
    }
}
void cli_uart_tx_complete(cli_device_t *d)
{
    if(!d)return;
    uint32_t mask=cli_lock();
    d->tx_bytes+=cli_ring_sent(&d->tx);
    cli_tx_kick(d);cli_unlock(mask);
}
void cli_uart_service_tx(cli_device_t *d)
{
    if(!d || !d->huart)return;
    uint32_t mask=cli_lock();
    uint32_t now=osKernelGetTickCount();
    bool active_timeout=d->tx.sending != 0u &&
        (uint32_t)(now-d->tx_start_tick)>CLI_TX_STALL_MS;
    bool start_timeout=cli_ring_used(&d->tx) != 0u && d->tx.sending == 0u && d->tx_start_blocked &&
        (uint32_t)(now-d->tx_start_blocked_tick)>CLI_TX_STALL_MS;
    if(active_timeout || start_timeout)
    {
#if AMS_CLI_UART_DMA
        if(cli_dma_stop(true)==HAL_OK) (void)HAL_UART_AbortTransmit(d->huart);
#else
        (void)HAL_UART_AbortTransmit(d->huart);
#endif
        cli_ring_clear(&d->tx);
        d->tx_start_blocked=false;
        if(active_timeout)d->tx_active_timeouts++;
        else d->tx_start_timeouts++;
        d->transport_failures++;
        d->tx_aborts++;d->report_cancel=true;
    }
    cli_tx_kick(d);cli_unlock(mask);
}

void cli_device_init(cli_device_t *dev, UART_HandleTypeDef *huart)
{
    if(dev == NULL)
    {
        return;
    }

    memset(dev,0,sizeof(*dev));dev->huart=huart;
    cli_lines_init(&dev->rx,dev->line,&dev->rx_queue[0][0],CLI_LINESZ,CLI_RX_QUEUE_DEPTH);
    dev->rx.urgent=cli_urgent_line;
    cli_ring_init(&dev->tx,dev->tx_queue,CLI_TX_QUEUE_BYTES,64u);
    dev->ret = HAL_OK;
    dev->report_buffer = NULL;
    dev->report_capacity = 0u;
    dev->report_used = 0u;
    dev->report_truncated = false;

    cli_uart_diag_clear(dev);
}

void cli_uart_diag_clear(cli_device_t *dev)
{
    if(dev == NULL)
    {
        return;
    }

    dev->uart_error_count = 0u;
    dev->uart_ore_count = 0u;
    dev->uart_fe_count = 0u;
    dev->uart_ne_count = 0u;
    dev->uart_pe_count = 0u;
    dev->uart_rto_count = 0u;
    dev->uart_dma_count = 0u;
    dev->uart_last_error = HAL_UART_ERROR_NONE;
    dev->rx_arm_count = 0u;
    dev->rx_recovery_count = 0u;
    dev->rx_rearm_fail_count = 0u;
    dev->rx_busy_count = 0u;
    dev->rx.dropped = 0u;
    dev->rx_last_status = HAL_OK;
}

void cli_uart_note_error(cli_device_t *dev, uint32_t error_code)
{
    if((dev == NULL) || (error_code == HAL_UART_ERROR_NONE))
    {
        return;
    }

    uint32_t mask=cli_lock();
    dev->transport_failures++;
    dev->uart_error_count++;
    dev->uart_last_error = error_code;

    if((error_code & HAL_UART_ERROR_ORE) != 0u)
    {
        dev->uart_ore_count++;
    }
    if((error_code & HAL_UART_ERROR_FE) != 0u)
    {
        dev->uart_fe_count++;
    }
    if((error_code & HAL_UART_ERROR_NE) != 0u)
    {
        dev->uart_ne_count++;
    }
    if((error_code & HAL_UART_ERROR_PE) != 0u)
    {
        dev->uart_pe_count++;
    }
    if((error_code & HAL_UART_ERROR_RTO) != 0u)
    {
        dev->uart_rto_count++;
    }
    if((error_code & HAL_UART_ERROR_DMA) != 0u)
    {
        dev->uart_dma_count++;
    }
    cli_unlock(mask);
}

HAL_StatusTypeDef cli_uart_start_rx(cli_device_t *dev)
{
    HAL_StatusTypeDef status;

    if((dev == NULL) || (dev->huart == NULL))
    {
        return HAL_ERROR;
    }

#if AMS_CLI_UART_DMA
    status = cli_dma_rx_start(dev);
#else
    status = HAL_UART_Receive_IT(dev->huart, &dev->c, 1u);
#endif
    dev->rx_last_status = status;

    if(status == HAL_OK)
    {
        dev->rx_arm_count++;
    }
    else if(status == HAL_BUSY)
    {
        dev->rx_busy_count++;
    }
    else
    {
        uint32_t mask=cli_lock();
        dev->rx_rearm_fail_count++;
        dev->transport_failures++;
        cli_unlock(mask);
    }

    return status;
}

void cli_uart_rx_complete(cli_device_t *dev)
{
    /* The HAL can call RxCplt before it handles a UART error. Rearming
     * here would clear ErrorCode while HAL is still deciding how to recover.
     * Do not dispatch the byte, especially if it is a line terminator. */
    if(dev == NULL || dev->huart == NULL ||
       HAL_UART_GetError(dev->huart) != HAL_UART_ERROR_NONE)
    {
        return;
    }
    cli_rx_byte(dev, dev->c);
    (void)cli_uart_start_rx(dev);
}

HAL_StatusTypeDef cli_uart_force_recover(cli_device_t *dev)
{
    UART_HandleTypeDef *huart;
    HAL_StatusTypeDef abort_status;
    HAL_StatusTypeDef arm_status;

    if((dev == NULL) || (dev->huart == NULL))
    {
        return HAL_ERROR;
    }

    huart = dev->huart;

    /* Preserve a completed command that is waiting for the CLI task, but
     * discard any partially received line because it may contain a damaged
     * byte from the UART fault. */
    uint32_t recover_mask=cli_lock();
    cli_lines_damaged(&dev->rx);

#if AMS_CLI_UART_DMA
    if(cli_dma_stop(false)!=HAL_OK) {cli_unlock(recover_mask);return HAL_ERROR;}
#endif
    abort_status = HAL_UART_AbortReceive(huart);
    if(abort_status != HAL_OK)
    {
        dev->rx_last_status = abort_status;
        dev->rx_rearm_fail_count++;
        dev->transport_failures++;
        cli_unlock(recover_mask);
        return abort_status;
    }

    __HAL_UART_CLEAR_FLAG(huart,
                          UART_CLEAR_OREF | UART_CLEAR_NEF |
                          UART_CLEAR_PEF | UART_CLEAR_FEF);
    __HAL_UART_SEND_REQ(huart, UART_RXDATA_FLUSH_REQUEST);
    huart->ErrorCode = HAL_UART_ERROR_NONE;

    if(AMS_CLI_UART_DMA) dev->rx_dma_recover_pending = false;
    arm_status = cli_uart_start_rx(dev);
    if(arm_status == HAL_OK)
    {
        dev->rx_recovery_count++;
    }

    cli_unlock(recover_mask);
    return arm_status;
}

HAL_StatusTypeDef cli_uart_service_rx(cli_device_t *dev)
{
    UART_HandleTypeDef *huart;
    uint32_t error_code;
#if !AMS_CLI_UART_DMA
    bool rx_irq_enabled;
#endif
    bool error_irq_enabled;

    if((dev == NULL) || (dev->huart == NULL))
    {
        return HAL_ERROR;
    }

    huart = dev->huart;
    cli_uart_service_tx(dev);
    error_code = HAL_UART_GetError(huart);
#if !AMS_CLI_UART_DMA
    rx_irq_enabled = ((huart->Instance->CR1 & USART_CR1_RXNEIE) != 0u);
#endif
    error_irq_enabled = ((huart->Instance->CR3 & USART_CR3_EIE) != 0u);

    if(AMS_CLI_UART_DMA && dev->rx_dma_recover_pending) return cli_uart_force_recover(dev);
    if(error_code != HAL_UART_ERROR_NONE)
    {
        /* Normally the HAL error callback records and clears this. Reaching
         * here means the callback did not complete recovery, so recover from
         * task context as a second line of defense. */
        cli_uart_note_error(dev, error_code);
        return cli_uart_force_recover(dev);
    }

    if((huart->RxState == HAL_UART_STATE_BUSY_RX) &&
#if AMS_CLI_UART_DMA
       ((DMA1_Stream1->CR & DMA_SxCR_EN) != 0u) &&
       ((huart->Instance->CR3 & USART_CR3_DMAR) != 0u) &&
       ((huart->Instance->CR1 & USART_CR1_IDLEIE) != 0u) && error_irq_enabled)
#else
       rx_irq_enabled && error_irq_enabled)
#endif
    {
        return HAL_OK;
    }

    /* READY means no one-byte receive is armed. BUSY_RX with disabled RX/error
     * interrupts is also inconsistent. Abort and re-arm either condition. */
    return cli_uart_force_recover(dev);
}

int cli_printline(cli_device_t *dev, char *line)
{
	static char nl[] = "\r\n";
	HAL_StatusTypeDef ret = 0;

    if((dev == NULL) || (dev->huart == NULL) || (line == NULL))
    {
        return HAL_ERROR;
    }

    size_t line_len = cli_bounded_strlen(line, CLI_LINESZ - 1u);

#if !(defined(AMS_HOST_TEST) && AMS_HOST_TEST)
	if(xPortIsInsideInterrupt())
	{
		/* Do not use UART TX from ISR context. HAL_UART_Transmit_IT() is not a
		 * print queue, and blocking UART TX from an IRQ is forbidden for timing. */
		return HAL_BUSY;
	}
#endif
    if(dev->report_cancel)return HAL_BUSY;
	if(dev->report_buffer != NULL)
	{
		/* A complete line is either stored or dropped. The CLI task flushes
		 * these NUL-delimited lines after it releases the SPI owner lock. */
		if((line_len + 1u) > (dev->report_capacity - dev->report_used))
		{
			dev->report_truncated = true;
			return HAL_ERROR;
		}
		memcpy(&dev->report_buffer[dev->report_used], line, line_len);
		dev->report_buffer[dev->report_used + line_len] = '\0';
		dev->report_used += line_len + 1u;
		return HAL_OK;
	}
#if defined(AMS_CAN_BOOT) && AMS_CAN_BOOT
	else if(dev->can_session)
	{
		return can_link_print(dev, line, (uint32_t)line_len);
	}
#endif
	else
	{
        uint32_t start=osKernelGetTickCount();
        for(;;)
        {
            cli_uart_service_tx(dev);
            uint32_t mask=cli_lock();
            if(dev->report_cancel){cli_unlock(mask);return HAL_BUSY;}
            if(cli_ring_free(&dev->tx)>=line_len+2u)
            {
                for(size_t i=0;i<line_len+2u;i++)
                {
                    cli_ring_put(&dev->tx,(i<line_len)?(uint8_t)line[i]:(uint8_t)nl[i-line_len]);
                }
                if(cli_ring_used(&dev->tx)>dev->tx_high_water)dev->tx_high_water=cli_ring_used(&dev->tx);
                cli_tx_kick(dev);cli_unlock(mask);break;
            }
            cli_unlock(mask);
            if((uint32_t)(osKernelGetTickCount()-start)>=CLI_TX_ENQUEUE_MS)
            {
                mask=cli_lock();
                dev->tx_dropped++;
                dev->transport_failures++;
                dev->report_cancel=true;
                cli_unlock(mask);
                return HAL_TIMEOUT;
            }
            osDelay(1u);
        }
	}
	return ret;
}
