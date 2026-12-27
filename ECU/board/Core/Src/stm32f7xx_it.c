/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    stm32f7xx_it.c
  * @brief   Interrupt Service Routines.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2024 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "app/update/ecu_ams_link.h"
#include "main.h"
#include "stm32f7xx_it.h"
/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "cmsis_os.h"
#include "app/app.h"
#include "board/stm32f767.h"
#include "string.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN TD */

/* USER CODE END TD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */
/* On entry LR holds the CPU's return code, and the main stack pointer still
 * points at the saved registers if the main stack was in use. */
#define CRASH_FROM_HANDLER(reason) \
  ecu_crash_exception((reason), (uintptr_t)__builtin_return_address(0), \
                      (uintptr_t)__builtin_dwarf_cfa())

#if ECU_LOGGER_CONTAINED
/* The CPU enters app/logging/logger_guard.c, which jumps here unless it was the logger. */
#define MemManage_Handler  ecu_mem_manage_fault
#define BusFault_Handler   ecu_bus_fault
#define UsageFault_Handler ecu_usage_fault
#endif
#if defined(ECU_CRASH_DUMP) && ECU_CRASH_DUMP
/* The CPU enters app/logging/crash_dump.c, which saves the registers and jumps here. */
#define HardFault_Handler  HardFault_after_registers
#define MemManage_Handler  MemManage_after_registers
#define BusFault_Handler   BusFault_after_registers
#define UsageFault_Handler UsageFault_after_registers
#endif

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN PV */
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN PFP */
static void can_irq(void);

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
#if 0
/* USER CODE END 0 */

/* External variables --------------------------------------------------------*/
extern CAN_HandleTypeDef hcan1;
extern TIM_HandleTypeDef htim5;
extern UART_HandleTypeDef huart7;
extern UART_HandleTypeDef huart3;
extern TIM_HandleTypeDef htim7;

/* USER CODE BEGIN EV */
#endif
extern TIM_HandleTypeDef htim7;
/* USER CODE END EV */

/******************************************************************************/
/*           Cortex-M7 Processor Interruption and Exception Handlers          */
/******************************************************************************/
/**
  * @brief This function handles Non maskable interrupt.
  */
void NMI_Handler(void)
{
  /* USER CODE BEGIN NonMaskableInt_IRQn 0 */

  ecu_force_safe_outputs();
  const bool clock = __HAL_RCC_GET_IT(RCC_IT_CSS) != 0;
  __HAL_RCC_CLEAR_IT(RCC_IT_CSS);
  ecu_crash_stop(clock ? ECU_CRASH_CLOCK : ECU_CRASH_NMI, NULL);
  /* USER CODE END NonMaskableInt_IRQn 0 */
  /* USER CODE BEGIN NonMaskableInt_IRQn 1 */
   while (1)
  {
  }
  /* USER CODE END NonMaskableInt_IRQn 1 */
}

/**
  * @brief This function handles Hard fault interrupt.
  */
void HardFault_Handler(void)
{
  /* USER CODE BEGIN HardFault_IRQn 0 */

  ecu_force_safe_outputs();
  CRASH_FROM_HANDLER(ECU_CRASH_HARD_FAULT);
  /* USER CODE END HardFault_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_HardFault_IRQn 0 */
    /* USER CODE END W1_HardFault_IRQn 0 */
  }
}

/**
  * @brief This function handles Memory management fault.
  */
void MemManage_Handler(void)
{
  /* USER CODE BEGIN MemoryManagement_IRQn 0 */

  ecu_force_safe_outputs();
  CRASH_FROM_HANDLER(ECU_CRASH_MEM_MANAGE);
  /* USER CODE END MemoryManagement_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_MemoryManagement_IRQn 0 */
    /* USER CODE END W1_MemoryManagement_IRQn 0 */
  }
}

/**
  * @brief This function handles Pre-fetch fault, memory access fault.
  */
void BusFault_Handler(void)
{
  /* USER CODE BEGIN BusFault_IRQn 0 */

  ecu_force_safe_outputs();
  CRASH_FROM_HANDLER(ECU_CRASH_BUS_FAULT);
  /* USER CODE END BusFault_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_BusFault_IRQn 0 */
    /* USER CODE END W1_BusFault_IRQn 0 */
  }
}

/**
  * @brief This function handles Undefined instruction or illegal state.
  */
void UsageFault_Handler(void)
{
  /* USER CODE BEGIN UsageFault_IRQn 0 */

  ecu_force_safe_outputs();
  CRASH_FROM_HANDLER(ECU_CRASH_USAGE_FAULT);
  /* USER CODE END UsageFault_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_UsageFault_IRQn 0 */
    /* USER CODE END W1_UsageFault_IRQn 0 */
  }
}

/**
  * @brief This function handles Debug monitor.
  */
void DebugMon_Handler(void)
{
  /* USER CODE BEGIN DebugMonitor_IRQn 0 */

  /* USER CODE END DebugMonitor_IRQn 0 */
  /* USER CODE BEGIN DebugMonitor_IRQn 1 */

  /* USER CODE END DebugMonitor_IRQn 1 */
}

/******************************************************************************/
/* STM32F7xx Peripheral Interrupt Handlers                                    */
/* Add here the Interrupt Handlers for the used peripherals.                  */
/* For the available peripheral interrupt handler names,                      */
/* please refer to the startup file (startup_stm32f7xx.s).                    */
/******************************************************************************/

/**
  * @brief This function handles CAN1 TX interrupts.
  */
void CAN1_TX_IRQHandler(void)
{
  timeline_irq_enter();
  can_irq();
  timeline_irq_exit();
}

/**
  * @brief This function handles CAN1 RX0 interrupts.
  */
void CAN1_RX0_IRQHandler(void)
{
  timeline_irq_enter();
  can_irq();
  timeline_irq_exit();
}

/**
  * @brief This function handles CAN1 RX1 interrupts (passive AMS detail).
  */
void CAN1_RX1_IRQHandler(void)
{
  timeline_irq_enter();
  can_irq();
  timeline_irq_exit();
}

/**
  * @brief This function handles CAN1 status change/error interrupts.
  */
void CAN1_SCE_IRQHandler(void)
{
  timeline_irq_enter();
  can_irq();
  timeline_irq_exit();
}

/**
  * @brief This function handles USART3 global interrupt.
  */
void USART3_IRQHandler(void)
{
  timeline_irq_enter();
  /* USER CODE BEGIN USART3_IRQn 0 */
	extern app_data_t app;

	UART_HandleTypeDef *huart3 = app.board.cli.huart;
#if 0
  /* USER CODE END USART3_IRQn 0 */
  HAL_UART_IRQHandler(&huart3);
  /* USER CODE BEGIN USART3_IRQn 1 */
#endif
  HAL_UART_IRQHandler(huart3);
  /* USER CODE END USART3_IRQn 1 */
  timeline_irq_exit();
}

/**
  * @brief This function handles TIM5 global interrupt.
  */
void TIM5_IRQHandler(void)
{
  timeline_irq_enter();
  /* USER CODE BEGIN TIM5_IRQn 0 */
	extern app_data_t app;

	TIM_HandleTypeDef *htim5 = app.board.stm32f767.htim5;
#if 0
  /* USER CODE END TIM5_IRQn 0 */
  HAL_TIM_IRQHandler(&htim5);
  /* USER CODE BEGIN TIM5_IRQn 1 */
#endif
  HAL_TIM_IRQHandler(htim5);
  /* USER CODE END TIM5_IRQn 1 */
  timeline_irq_exit();
}

/**
  * @brief This function handles TIM7 global interrupt.
  */
void TIM7_IRQHandler(void)
{
  timeline_irq_enter();
  /* USER CODE BEGIN TIM7_IRQn 0 */

  /* USER CODE END TIM7_IRQn 0 */
  HAL_TIM_IRQHandler(&htim7);
  /* USER CODE BEGIN TIM7_IRQn 1 */

  /* USER CODE END TIM7_IRQn 1 */
  timeline_irq_exit();
}

/**
  * @brief This function handles UART7 global interrupt.
  */
void UART7_IRQHandler(void)
{
  timeline_irq_enter();
  /* USER CODE BEGIN UART7_IRQn 0 */
	extern app_data_t app;

	UART_HandleTypeDef *huart7 = app.board.stm32f767.huart7;
#if 0
  /* USER CODE END UART7_IRQn 0 */
  HAL_UART_IRQHandler(&huart7);
  /* USER CODE BEGIN UART7_IRQn 1 */
#endif
  HAL_UART_IRQHandler(huart7);
  /* USER CODE END UART7_IRQn 1 */
  timeline_irq_exit();
}

/* USER CODE BEGIN 1 */
/* An overrun (or any error HAL treats as blocking) ends IT reception:
 * HAL sets RxState back to READY and calls this. Without re-arming, the CLI
 * stayed deaf until reset. Non-blocking errors (noise/framing/parity) keep
 * reception running (RxState still BUSY_RX), so only re-arm when HAL has
 * actually stopped. The partial line is discarded. */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
	extern app_data_t app;
	cli_t *cli = &app.board.cli;

	if((cli->huart == NULL) || (huart == NULL) || (cli->huart->Instance != huart->Instance))
	{
		return;
	}
	if(app.cli_uart_error_count != UINT32_MAX)
	{
		app.cli_uart_error_count++;
	}
	__HAL_UART_CLEAR_FLAG(huart, UART_CLEAR_OREF | UART_CLEAR_NEF |
	                             UART_CLEAR_PEF | UART_CLEAR_FEF);
	if(huart->RxState == HAL_UART_STATE_READY)
	{
		cli_lines_damaged(&cli->rx);
		app.cli_fault = (HAL_UART_Receive_IT(cli->huart, (uint8_t *)&cli->c, 1) != HAL_OK);
	}
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
	extern app_data_t app;
	cli_t *const cli = &app.board.cli;
	if((cli->huart != NULL) && (cli->huart->Instance == huart->Instance)) cli_tx_done_isr(cli);
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart){
	extern app_data_t app;
	cli_t *cli = &app.board.cli;
	HAL_StatusTypeDef ret;

	if((cli->huart != NULL) && (cli->huart->Instance == huart->Instance))
	{
		cli_lines_byte(&cli->rx, cli->c);
		if(cli->rx.count != 0u) task_wake_isr(app.cli_task);

		ret = HAL_UART_Receive_IT(cli->huart, (uint8_t *)&cli->c, 1);
		app.cli_fault = (ret != HAL_OK);
	}
}


/* A FIFO0 (protected traffic) overrun or receive failure inhibits torque/RTD.
 * Record when it happened and how many protected frames had been accepted so
 * the CAN task can clear it once clean reception resumes (see
 * ecu_can_rx_fault_may_clear). Every new fault re-arms the hold. */
static void ecu_can_note_rx0_fault(void)
{
    extern app_data_t app;
    app.canbus_rx_fault = true;
    app.can_rx_fault_tick = HAL_GetTick();
    app.can_rx_fault_accept_mark = app.board.canbus.rx0_accepted_count;
    app.can_rx_fault_position = can_rx_written();
}

/* Store up to `budget` frames from one receive FIFO for app/tasks/can_rx_task.c. FIFO0 holds only
 * protected AMS (0x680..0x68C) and CM200 frames; FIFO1 holds the rest. Returns how many it took.
 * The bound keeps a busy bus from taking all interrupt time. */
static uint8_t ecu_can_drain_fifo(unsigned fifo, uint8_t budget)
{
	extern app_data_t app;
	canbus_t *canbus = &app.board.canbus;
    can_frame_t rx;
    uint8_t received = 0u;

    for(received = 0u; (received < budget) && can_receive(fifo, &rx); received++)
    {
        can_rx_frame_t frame;
        if((fifo == 1u) && (canbus->rx1_frame_count != UINT32_MAX))
        {
            canbus->rx1_frame_count++;
        }

        frame.tick = HAL_GetTick();
        frame.length = rx.dlc;
        frame.is_standard = !rx.ext;
        frame.is_remote = rx.remote;
        frame.id = rx.id;
        memcpy(frame.data, rx.data, sizeof(frame.data));
        frame.needed = (fifo == 0u);
        if(frame.is_standard && !frame.is_remote)
        {
            /* These two only copy the message for a task that asked for it. */
            if(ecu_ams_link_rx_isr(frame.id, frame.length, frame.data, frame.tick))
            {
                continue;
            }
            if(frame.id == CANBUS_REQUEST_ID)
            {
                canbus_request_isr(canbus, frame.length, frame.data);
                continue;
            }
        }
        if(!can_rx_put_isr(&frame))
        {
            /* A lost message, as when the FIFO of the chip overruns. */
            if(frame.needed)
            {
                app.can_rx_overrun_count++;
                ecu_can_note_rx0_fault();
            }
            else if(app.can_rx1_overrun_count != UINT32_MAX)
            {
                app.can_rx1_overrun_count++;
            }
        }
    }
    if(received != 0u)
    {
        task_wake_isr(app.can_rx_task);
    }
    return received;
}

static void ecu_can_drain_fifo0(void)
{
	extern app_data_t app;
    const bool dwt_timing = stm32f767_cycle_counter_available();
    const uint32_t isr_start_cycles = dwt_timing ?
        stm32f767_cycle_counter_read() : 0u;
    const uint8_t received =
        ecu_can_drain_fifo(0u, CANBUS_RX_ISR_BUDGET);

    if(app.can_rx_isr_callback_count != UINT32_MAX)
    {
        app.can_rx_isr_callback_count++;
    }
    if((received >= CANBUS_RX_ISR_BUDGET) &&
       can_waiting(0u) &&
       (app.can_rx_isr_budget_exhaust_count != UINT32_MAX))
    {
        app.can_rx_isr_budget_exhaust_count++;
    }
    if(dwt_timing)
    {
        const uint32_t elapsed =
            (uint32_t)(stm32f767_cycle_counter_read() - isr_start_cycles);
        app.can_rx_isr_last_cycles = elapsed;
        if(elapsed > app.can_rx_isr_max_cycles)
        {
            app.can_rx_isr_max_cycles = elapsed;
        }
    }
}

/* All four CAN interrupts: whichever comes first takes what there is. */
static void can_irq(void)
{
    extern app_data_t app;
    canbus_t *canbus = &app.board.canbus;
    const can_events_t events = can_events();
    const uint8_t type = events.error ? can_error_type() : 0u;
    const uint32_t error_code = canbus_error_code(&events, type);
    const uint32_t report = canbus_events_isr(canbus, &events, error_code);

    if((events.waiting & 1u) != 0u) ecu_can_drain_fifo0();
    /* A small bound, so that the messages above never wait long for these. */
    if((events.waiting & 2u) != 0u) (void)ecu_can_drain_fifo(1u, CANBUS_RX1_ISR_BUDGET);
    if(error_code == 0u) return;

    app.can_error_code = error_code;
    if(type != 0u) can_errors_note(&app.can_errors, type);

    /* A hardware fault only for trouble of the controller: error passive and bus-off. Single
     * bus errors, the warning and a lost message are normal on a CAN bus: with one try for each
     * message, the 0x0C0 command regularly loses its turn to the lower ids of the CM200. Losing the
     * AMS or the CM200 is caught by the age of their messages and of the last command. */
    if((report & (CANBUS_ERROR_PASSIVE | CANBUS_ERROR_BUS_OFF)) != 0u)
    {
        app.canbus_hw_fault = true;
    }
    else if(((report & ~(CANBUS_ERROR_RX0_FULL | CANBUS_ERROR_RX1_FULL)) != 0u) &&
            (app.can_soft_error_count != UINT32_MAX))
    {
        app.can_soft_error_count++;
    }
    if((error_code & CANBUS_ERROR_RX0_FULL) != 0u)
    {
        app.can_rx_overrun_count++;
        ecu_can_note_rx0_fault();
    }
    if(((error_code & CANBUS_ERROR_RX1_FULL) != 0u) &&
       (app.can_rx1_overrun_count != UINT32_MAX))
    {
        app.can_rx1_overrun_count++;
    }
}

void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim) {
	extern app_data_t app;
	(void)pulse_in_isr(&app.board.cool_flow, htim, HAL_GetTick());
}
/* USER CODE END 1 */
