/**
 * @file cli.h
 * @author Mahad Faisal* (current implementation, 2026)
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
#include <stddef.h>
#include <string.h>

#include "stm32f7xx_hal.h"
#include "config/ams_build_profile.h"
#include "platform/cli/cli_core.h"

#define CLI_LINESZ 128
#define MAXTOKS (CLI_LINESZ / 2)
#define CLI_RX_QUEUE_DEPTH 4u
#define CLI_TX_QUEUE_BYTES 4096u

enum
{
    CLI_RESULT_REFUSED=-10,
    CLI_RESULT_BUSY=-11,
    CLI_RESULT_BAD_ARGS=-12,
    CLI_RESULT_NOT_FOUND=-13,
    CLI_RESULT_UNAVAILABLE=-14,
    CLI_RESULT_TRUNCATED=-15,
    CLI_RESULT_HW_ERROR=-16,
};


static inline size_t cli_bounded_strlen(const char *s, size_t max_len)
{
    size_t len = 0u;

    if(s == NULL)
    {
        return 0u;
    }

    while((len < max_len) && (s[len] != '\0'))
    {
        len++;
    }

    return len;
}

typedef struct {
    uint8_t c;
	UART_HandleTypeDef *huart;
    cli_lines_t rx;
    char line[CLI_LINESZ];
    char rx_queue[CLI_RX_QUEUE_DEPTH][CLI_LINESZ];
    unsigned int msg_proc;
    unsigned int msg_valid;
    volatile bool stop_requested, stop_ack_pending, report_cancel;
    volatile uint32_t stop_count, stop_applied_tick;
    uint32_t command_stop_count;
    uint32_t command_last_ms, command_max_ms;
    uint8_t tx_queue[CLI_TX_QUEUE_BYTES];
    cli_ring_t tx;
    volatile uint32_t tx_start_tick, tx_bytes, tx_dropped, tx_errors, tx_aborts, tx_high_water;
    volatile uint32_t tx_start_blocked_tick, tx_start_timeouts, tx_active_timeouts;
    volatile bool tx_start_blocked;
    volatile bool tx_discard_pending;
    volatile bool rx_dma_recover_pending;
    volatile uint32_t rx_dma_events, rx_dma_overruns;
    HAL_StatusTypeDef ret;
    /* CLI-task-only bounded report staging. Never transmit UART while the
     * CLI owns the ADBMS transport lock. */
    char *report_buffer;
    size_t report_capacity;
    size_t report_used;
    bool report_truncated;
    /* The command being run came over CAN: answer there. CLI task only. */
    bool can_session;

    /* USART3 RX health and recovery diagnostics. These fields are shared
     * between interrupt and task context, so keep them volatile. */
    volatile uint32_t uart_error_count;
    volatile uint32_t uart_ore_count;
    volatile uint32_t uart_fe_count;
    volatile uint32_t uart_ne_count;
    volatile uint32_t uart_pe_count;
    volatile uint32_t uart_rto_count;
    volatile uint32_t uart_dma_count;
    volatile uint32_t uart_last_error;
    volatile uint32_t rx_arm_count;
    volatile uint32_t rx_recovery_count;
    volatile uint32_t rx_rearm_fail_count;
    volatile uint32_t rx_busy_count;
    volatile uint32_t transport_failures;
    volatile HAL_StatusTypeDef rx_last_status;
} cli_device_t;

/* ISR producer / critical-section task consumer. A stop line is a bounded
 * lexical request; only the supervisor applies control policy. */
static inline bool cli_stop_line(const char *s)
{
#if (AMS_BUILD_PROFILE == AMS_PROFILE_VEHICLE) && !AMS_ENABLE_SERVICE_CLI
    return (void)s, false; /* read-only build: STOP would open the AIRs */
#endif
    while(*s==' ' || *s=='\t')s++;
    const char *verb;
    size_t len;
    if(strncmp(s,"state",5u)==0) {s+=5; verb="stop"; len=4u;}
    else if(strncmp(s,"chargerpower",12u)==0) {s+=12; verb="off"; len=3u;}
    else return false;
    if(*s!=' ' && *s!='\t')return false;
    while(*s==' ' || *s=='\t')s++;
    if(strncmp(s,verb,len)!=0)return false;
    s+=len; while(*s==' ' || *s=='\t')s++;
    return *s=='\0';
}
/* A stop line does not wait behind other lines: it takes their place. */
static inline bool cli_urgent_line(cli_lines_t *in, const char *line)
{
    cli_device_t *const d=(cli_device_t *)((char *)in-offsetof(cli_device_t,rx));
    if(!cli_stop_line(line))return false;
    d->stop_requested=true;d->report_cancel=true;d->tx_discard_pending=true;
    cli_lines_clear(in);
    return true;
}
static inline void cli_queues_init(cli_device_t *d)
{
    cli_lines_init(&d->rx,d->line,&d->rx_queue[0][0],CLI_LINESZ,CLI_RX_QUEUE_DEPTH);
    d->rx.urgent=cli_urgent_line;
    cli_ring_init(&d->tx,d->tx_queue,CLI_TX_QUEUE_BYTES,64u);
}
static inline void cli_rx_byte(cli_device_t *d, uint8_t c) { cli_lines_byte(&d->rx,c); }
static inline bool cli_take_line(cli_device_t *d, char out[CLI_LINESZ])
{
    if(d->stop_requested || !cli_lines_take(&d->rx,out))return false;
    d->msg_proc++;
    return true;
}

void cli_device_init(cli_device_t *dev, UART_HandleTypeDef *huart);
HAL_StatusTypeDef cli_uart_start_rx(cli_device_t *dev);
void cli_uart_rx_complete(cli_device_t *dev);
HAL_StatusTypeDef cli_uart_service_rx(cli_device_t *dev);
HAL_StatusTypeDef cli_uart_force_recover(cli_device_t *dev);
void cli_uart_note_error(cli_device_t *dev, uint32_t error_code);
void cli_uart_diag_clear(cli_device_t *dev);
int cli_printline(cli_device_t *dev, char *line);
void cli_uart_tx_complete(cli_device_t *dev);
#if AMS_CLI_UART_DMA
void cli_uart_dma_rx_event(cli_device_t *dev);
void cli_uart_dma_irq(cli_device_t *dev);
void cli_uart_dma_tx_irq(cli_device_t *dev);
#endif
void cli_uart_service_tx(cli_device_t *dev);

#endif
