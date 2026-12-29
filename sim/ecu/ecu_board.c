/* ecu_board.c - see ecu_board.h. Author: Mahad Faisal (2026) */
#include "sim/ecu/ecu_board.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#include "app/app.h"
#include "drivers/sensors/mpu6050.h"
#include "drivers/storage/sdcard_service.h"
#include "fatfs.h"
#include "platform/health/chip_supply.h"
#include "platform/hw/adc.h"
#include "platform/hw/watchdog.h"
#include "sim/kernel/sim_kernel.h"
#include "storage/sd_card_sim.h"

/* The interrupt handlers of board/Core/Src/stm32f7xx_it.c and the pin logger. */
void CAN1_TX_IRQHandler(void);
void CAN1_RX0_IRQHandler(void);
void CAN1_RX1_IRQHandler(void);
void CAN1_SCE_IRQHandler(void);
void USART3_IRQHandler(void);
void UART7_IRQHandler(void);
void TIM5_IRQHandler(void);
void EXTI2_IRQHandler(void);
void EXTI15_10_IRQHandler(void);

ADC_HandleTypeDef hadc1 = { .Instance = ADC1 }, hadc2 = { .Instance = ADC2 }, hadc3 = { .Instance = ADC3 };
CAN_HandleTypeDef hcan1 = { .Instance = CAN1 };
I2C_HandleTypeDef hi2c2 = { .Instance = I2C2 };
RTC_HandleTypeDef hrtc = { .Instance = RTC };
SPI_HandleTypeDef hspi6 = { .Instance = SPI6 };
TIM_HandleTypeDef htim3 = { .Instance = TIM3 }, htim4 = { .Instance = TIM4 }, htim5 = { .Instance = TIM5 };
TIM_HandleTypeDef htim7 = { .Instance = TIM7 };
UART_HandleTypeDef huart3 = { .Instance = USART3 }, huart7 = { .Instance = UART7 };
uint32_t SystemCoreClock = 216000000u;

ecu_board_state_t ecu_board_state;
#define S ecu_board_state

static void stop(const char *why)
{
    printf("ECU RESET at %llu ms: %s\n", (unsigned long long)(sim_now / 1000u), why);
    fflush(stdout);
    _exit(3);
}
void ecu_board_reset(void) { stop("the program stopped itself (crash or failed check)"); }

/* Until the tasks run, start-up takes no time. */
static void spend_us(uint64_t us)
{
    if(sim_in_task()) sim_spend_until(sim_now + us);
}
void HAL_Delay(uint32_t ms) { spend_us(ms * 1000ull); }

/* ------------------------------------------------------------------ interrupts */

static bool irq_off[128];       /* CubeMX switches on all that are used, the program some off */
void HAL_NVIC_SetPriority(IRQn_Type irq, uint32_t priority, uint32_t sub) { (void)irq; (void)priority; (void)sub; }
void HAL_NVIC_EnableIRQ(IRQn_Type irq) { irq_off[irq] = false; }
void HAL_NVIC_DisableIRQ(IRQn_Type irq) { irq_off[irq] = true; }
void pre_kernel_mask_irqs(void) { }

/* ------------------------------------------------------------------------ pins */

static const struct { GPIO_TypeDef *port; uint16_t pin; IRQn_Type irq; } inputs[] = {
    { RTD_Go_GPIO_Port, RTD_Go_Pin, 0 }, { MTR_Ok_GPIO_Port, MTR_Ok_Pin, 0 },
    { TSAL_HV_SIG_GPIO_Port, TSAL_HV_SIG_Pin, 0 },
    { MTR_Fault_GPIO_Port, MTR_Fault_Pin, EXTI2_IRQn }, { IMD_Fail_GPIO_Port, IMD_Fail_Pin, EXTI15_10_IRQn },
    { BMS_Fail_GPIO_Port, BMS_Fail_Pin, EXTI15_10_IRQn }, { BSPD_OK_GPIO_Port, BSPD_OK_Pin, EXTI15_10_IRQn } };

GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint16_t pin) { return car_input(port, pin) ? GPIO_PIN_SET : GPIO_PIN_RESET; }

void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState level)
{
    const bool high = level != GPIO_PIN_RESET;
    if((port == SPI6_NSS_GPIO_Port) && (pin == SPI6_NSS_Pin)) sd_sim_select(!high);
    else car_output(port, pin, high);
}

/* Code that writes the set/reset register itself: ecu_force_safe_outputs(). */
static void take_direct_writes(void)
{
    GPIO_TypeDef *const ports[] = { GPIOA, GPIOB, GPIOF };
    for(uint32_t i = 0u; i < 3u; i++)
    {
        const uint32_t set = ports[i]->BSRR;
        ports[i]->BSRR = 0u;
        for(uint32_t bit = 0u; (set != 0u) && (bit < 16u); bit++)
        {
            if((set & (1u << bit)) != 0u) car_output(ports[i], (uint16_t)(1u << bit), true);
            else if((set & (1u << (bit + 16u))) != 0u) car_output(ports[i], (uint16_t)(1u << bit), false);
        }
    }
}

void ecu_board_pins(void)
{
    take_direct_writes();
    for(uint32_t i = 0u; i < (sizeof(inputs) / sizeof(inputs[0])); i++)
    {
        const uint32_t pin = inputs[i].pin;
        const bool high = car_input(inputs[i].port, inputs[i].pin);
        if(((inputs[i].port->IDR & pin) != 0u) == high) continue;
        inputs[i].port->IDR ^= pin;
        if((inputs[i].irq == 0) || ((EXTI->IMR & pin) == 0u) || irq_off[inputs[i].irq]) continue;
        EXTI->PR = pin;
        if(inputs[i].irq == EXTI2_IRQn) EXTI2_IRQHandler(); else EXTI15_10_IRQHandler();
        EXTI->PR = 0u;
    }
}

/* -------------------------------------------------------- ADC, PWM, pulse input */

static uint32_t selected[3];
static uint32_t *channel_of(const ADC_HandleTypeDef *adc) { return &selected[(adc == &hadc1) ? 0 : (adc == &hadc2) ? 1 : 2]; }

HAL_StatusTypeDef adc_select(const adc_t *input)
{
    if(input->channel != ADC_FIXED_CHANNEL) *channel_of(input->adc) = input->channel;
    return HAL_OK;
}
HAL_StatusTypeDef adc_sample(const adc_t *input, uint16_t *count)
{
    *count = car_adc(input->adc, *channel_of(input->adc));
    return HAL_OK;
}
HAL_StatusTypeDef adc_read(const adc_t *input, uint16_t *count)
{
    (void)adc_select(input);
    return adc_sample(input, count);
}

#define FLOW_HZ 100u
#define FLOW_CLOCK_HZ 108000000u
static uint64_t flow_at = SIM_NEVER;
HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *timer, uint32_t channel) { (void)timer; (void)channel; return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_Base_Start(TIM_HandleTypeDef *timer) { (void)timer; return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_IC_Start(TIM_HandleTypeDef *timer, uint32_t channel) { (void)timer; (void)channel; return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_IC_Start_IT(TIM_HandleTypeDef *timer, uint32_t channel)
{
    (void)channel;
    timer->Instance->CCR1 = FLOW_CLOCK_HZ / FLOW_HZ;
    timer->Instance->CCR2 = FLOW_CLOCK_HZ / FLOW_HZ / 2u;
    flow_at = sim_now + 1000000u / FLOW_HZ;
    return HAL_OK;
}
uint32_t HAL_TIM_ReadCapturedValue(const TIM_HandleTypeDef *timer, uint32_t channel)
{
    return (channel == TIM_CHANNEL_1) ? timer->Instance->CCR1 : timer->Instance->CCR2;
}
void HAL_TIM_IRQHandler(TIM_HandleTypeDef *timer) { HAL_TIM_IC_CaptureCallback(timer); }

/* ---------------------------------------------------------------- serial ports */

#define UART_BYTE_US 87u        /* 115200 baud */
typedef struct
{
    UART_HandleTypeDef *handle;
    uint64_t sent_at;           /* SIM_NEVER: nothing on the way */
    uint8_t *to;                /* the ECU waits for a byte */
} uart_t;
static uart_t uart3 = { &huart3, SIM_NEVER, NULL };
static const char *typed;       /* rest of the line that is typed */
static char typed_line[256];
static uint64_t type_at = SIM_NEVER;

static void printed(const UART_HandleTypeDef *uart, const uint8_t *bytes, uint32_t n)
{
    if(uart != &huart3) { S.dashboard_bytes += n; return; }
    for(uint32_t i = 0u; i < n; i++)
    {
        if(S.cli_bytes >= (sizeof(S.cli) - 1u))
        {
            const uint32_t half = sizeof(S.cli) / 2u;
            memmove(S.cli, &S.cli[half], S.cli_bytes - half);
            S.cli_bytes -= half;
        }
        S.cli[S.cli_bytes++] = (char)bytes[i];
        S.cli[S.cli_bytes] = '\0';
    }
}
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *uart, const uint8_t *bytes, uint16_t n, uint32_t timeout)
{
    (void)timeout;
    printed(uart, bytes, n);
    spend_us((uint64_t)n * UART_BYTE_US);
    return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *uart, const uint8_t *bytes, uint16_t n)
{
    if((uart != &huart3) || (uart3.sent_at != SIM_NEVER)) return HAL_BUSY;
    printed(uart, bytes, n);
    uart->TxXferCount = n;
    uart3.sent_at = sim_now + (uint64_t)n * UART_BYTE_US;
    return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_AbortTransmit(UART_HandleTypeDef *uart)
{
    (void)uart;
    uart3.sent_at = SIM_NEVER;
    return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *uart, uint8_t *to, uint16_t n)
{
    if((uart != &huart3) || (n != 1u) || (uart3.to != NULL)) return HAL_BUSY;
    uart3.to = to;
    return HAL_OK;
}
/* Called by the real interrupt handler. */
void HAL_UART_IRQHandler(UART_HandleTypeDef *uart)
{
    if(uart != &huart3) return;
    if(uart3.sent_at <= sim_now)
    {
        uart3.sent_at = SIM_NEVER;
        uart->TxXferCount = 0u;
        HAL_UART_TxCpltCallback(uart);
    }
    if(type_at <= sim_now)
    {
        const uint8_t byte = (uint8_t)*typed++;
        type_at = (*typed != '\0') ? sim_now + UART_BYTE_US : SIM_NEVER;
        uint8_t *const to = uart3.to;
        uart3.to = NULL;
        if(to != NULL)
        {
            *to = byte;
            HAL_UART_RxCpltCallback(uart);
        }
    }
}
void ecu_board_type(const char *line)
{
    (void)snprintf(typed_line, sizeof(typed_line), "%s\r", line);
    typed = typed_line;
    type_at = sim_now + UART_BYTE_US;
}

/* ------------------------------------------------------- motion sensor (MPU6050) */

#define I2C_BYTE_US 26u         /* hi2c2.Init.Timing at 54 MHz */
#define SAMPLE_BYTES MPU6050_SAMPLE_BYTES
static struct
{
    uint8_t reg[128];
    uint64_t fifo_start;        /* it runs since then */
    uint64_t taken;             /* samples read since then */
} mpu;

static uint64_t mpu_waiting(void)
{
    if((mpu.reg[REG_USER_CTRL] & 0x40u) == 0u) return 0u;
    const uint64_t made = (sim_now - mpu.fifo_start) / (1000u * (1u + mpu.reg[REG_SMPLRT_DIV]));
    const uint64_t most = MPU6050_FIFO_BYTES / SAMPLE_BYTES;
    return ((made - mpu.taken) > most) ? most : made - mpu.taken;
}
HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef *i2c, uint16_t address, uint32_t trials, uint32_t timeout)
{
    (void)i2c; (void)trials; (void)timeout;
    spend_us(I2C_BYTE_US);
    return (address == (MPU6050_ADDR1 << 1u)) ? HAL_OK : HAL_ERROR;
}
HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef *i2c, uint16_t address, uint16_t at, uint16_t size,
                                    uint8_t *data, uint16_t n, uint32_t timeout)
{
    (void)i2c; (void)address; (void)size; (void)timeout;
    spend_us((2u + n) * I2C_BYTE_US);
    for(uint16_t i = 0u; i < n; i++) mpu.reg[(at + i) & 0x7Fu] = data[i];
    if(at == REG_USER_CTRL)
    {
        mpu.fifo_start = sim_now;
        mpu.taken = 0u;
    }
    return HAL_OK;
}
HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *i2c, uint16_t address, uint16_t at, uint16_t size,
                                   uint8_t *data, uint16_t n, uint32_t timeout)
{
    (void)i2c; (void)address; (void)size; (void)timeout;
    spend_us((3u + n) * I2C_BYTE_US);
    memset(data, 0, n);
    if(at == REG_FIFO_COUNT_H)
    {
        const uint64_t bytes = mpu_waiting() * SAMPLE_BYTES;
        data[0] = (uint8_t)(bytes >> 8u);
        data[1] = (uint8_t)bytes;
    }
    else if(at == REG_FIFO_R_W)
    {
        data[4] = 0x40u;        /* the car stands still: 1 g down */
        mpu.taken++;
        S.motion_samples++;
    }
    else for(uint16_t i = 0u; i < n; i++) data[i] = mpu.reg[(at + i) & 0x7Fu];
    return HAL_OK;
}

/* --------------------------------------------------------------------- SD card */

/* A call takes a moment beside the bits. Not measured on the board. */
#define SPI_CALL_NS 1000u
static void spi_time(uint32_t bytes)
{
    static uint32_t ns;
    const uint32_t divider = 2u << ((hspi6.Instance->CR1 & SPI_CR1_BR) >> SPI_CR1_BR_Pos);
    ns += SPI_CALL_NS + (uint32_t)((uint64_t)bytes * 8000u * divider / 108u);
    spend_us(ns / 1000u);
    ns %= 1000u;
}
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *spi, const uint8_t *tx, uint8_t *rx, uint16_t n, uint32_t timeout)
{
    (void)spi; (void)timeout;
    for(uint16_t i = 0u; i < n; i++) rx[i] = sd_sim_transfer(tx[i]);
    spi_time(n);
    return HAL_OK;
}
HAL_StatusTypeDef HAL_SPI_Transmit(SPI_HandleTypeDef *spi, const uint8_t *tx, uint16_t n, uint32_t timeout)
{
    (void)spi; (void)timeout;
    for(uint16_t i = 0u; i < n; i++) (void)sd_sim_transfer(tx[i]);
    spi_time(n);
    return HAL_OK;
}

/* In a process of its own, so that the ECU's code starts untouched afterwards. */
static void format_card(void)
{
    const size_t size = 4096u * 512u;   /* all that formatting writes */
    uint8_t *const made = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if(made == MAP_FAILED) { perror("mmap"); exit(2); }
    fflush(NULL);
    const pid_t child = fork();
    if(child == 0)
    {
        static uint8_t work[4096];
        sdcard_service_init();
        const bool ok = (sdcard_service_card_init() == FR_OK) &&
                        (f_mkfs(USERPath, FM_ANY, 0u, work, sizeof(work)) == FR_OK);
        memcpy(made, sd_sim_blocks, size);
        _exit(ok ? 0 : 1);
    }
    int status = -1;
    if((child < 0) || (waitpid(child, &status, 0) != child) || (status != 0))
    {
        fprintf(stderr, "the simulated SD card could not be formatted\n");
        exit(2);
    }
    memcpy(sd_sim_blocks, made, size);
    (void)munmap(made, size);
}
bool ecu_board_save_card(const char *path)
{
    static const uint8_t empty[512];
    FILE *const f = fopen(path, "wb");
    if(f == NULL) return false;
    bool ok = true;
    for(uint32_t i = 0u; ok && (i < SD_SIM_BLOCKS); i++)
    {
        /* Gaps for empty blocks: the image takes little space. */
        if(memcmp(sd_sim_blocks[i], empty, sizeof(empty)) == 0) ok = fseek(f, 512, SEEK_CUR) == 0;
        else ok = fwrite(sd_sim_blocks[i], 512u, 1u, f) == 1u;
    }
    ok = ok && (fflush(f) == 0) && (ftruncate(fileno(f), (off_t)SD_SIM_BLOCKS * 512) == 0);
    return (fclose(f) == 0) && ok;
}

/* ----------------------------------------------------------------------- clock */

HAL_StatusTypeDef HAL_RTC_GetTime(RTC_HandleTypeDef *rtc, RTC_TimeTypeDef *time, uint32_t format)
{
    (void)rtc; (void)format;
    const uint32_t s = (uint32_t)(sim_now / 1000000u);
    *time = (RTC_TimeTypeDef){ .Hours = (uint8_t)(12u + s / 3600u), .Minutes = (uint8_t)(s / 60u % 60u), .Seconds = (uint8_t)(s % 60u) };
    return HAL_OK;
}
HAL_StatusTypeDef HAL_RTC_GetDate(RTC_HandleTypeDef *rtc, RTC_DateTypeDef *date, uint32_t format)
{
    (void)rtc; (void)format;
    *date = (RTC_DateTypeDef){ .Date = 1u, .Month = 1u, .Year = 27u, .WeekDay = RTC_WEEKDAY_FRIDAY };
    return HAL_OK;
}
HAL_StatusTypeDef HAL_RTC_SetTime(RTC_HandleTypeDef *rtc, RTC_TimeTypeDef *time, uint32_t format) { (void)rtc; (void)time; (void)format; return HAL_OK; }
HAL_StatusTypeDef HAL_RTC_SetDate(RTC_HandleTypeDef *rtc, RTC_DateTypeDef *date, uint32_t format) { (void)rtc; (void)date; (void)format; return HAL_OK; }
uint32_t HAL_RCC_GetPCLK1Freq(void) { return 54000000u; }

/* ------------------------------------------------------------------------- CAN */

#define FIFO_DEPTH 3u
static can_config_t can;
static struct { can_frame_t frame[FIFO_DEPTH]; uint32_t count; bool overrun; } fifo[2];
static can_events_t happened;

void ecu_board_can_started(const can_config_t *config)
{
    can = *config;
    memset(fifo, 0, sizeof(fifo));
    memset(&happened, 0, sizeof(happened));
}
/* The FIFO that the filters choose for an 11-bit data message, or -1. A list beats a mask. */
static int filter(const can_frame_t *frame)
{
    const uint32_t seen = CAN_FILTER_ID(frame->id);
    for(uint32_t pass = 0u; pass < 2u; pass++)
    {
        for(uint32_t i = 0u; i < can.filters; i++)
        {
            const can_filter_t *const f = &can.filter[i];
            if(f->disabled || f->wide || (f->list != (pass == 0u))) continue;
            const uint32_t half[4] = { f->fr1 & 0xFFFFu, f->fr1 >> 16u, f->fr2 & 0xFFFFu, f->fr2 >> 16u };
            const bool hit = f->list ? ((half[0] == seen) || (half[1] == seen) || (half[2] == seen) || (half[3] == seen))
                                     : ((((half[0] ^ seen) & half[1]) == 0u) || (((half[2] ^ seen) & half[3]) == 0u));
            if(hit) return f->fifo;
        }
    }
    return -1;
}
bool ecu_board_can_rx(const can_frame_t *frame)
{
    const int to = (frame->ext || frame->remote) ? -1 : filter(frame);
    if(to < 0) return false;
    if(fifo[to].count == FIFO_DEPTH) fifo[to].overrun = true;
    else fifo[to].frame[fifo[to].count++] = *frame;
    S.can_rx[to]++;
    const IRQn_Type irq = (to == 0) ? CAN1_RX0_IRQn : CAN1_RX1_IRQn;
    if(((can.receive_events & (1u << to)) == 0u) || irq_off[irq]) return true;
    if(to == 0) CAN1_RX0_IRQHandler(); else CAN1_RX1_IRQHandler();
    return true;
}
void ecu_board_can_event(can_events_t events)
{
    happened = events;
    if(events.error) CAN1_SCE_IRQHandler(); else CAN1_TX_IRQHandler();
}
bool can_receive(unsigned from, can_frame_t *frame)
{
    if(fifo[from].count == 0u) return false;
    *frame = fifo[from].frame[0];
    fifo[from].count--;
    memmove(&fifo[from].frame[0], &fifo[from].frame[1], (FIFO_DEPTH - 1u) * sizeof(*frame));
    return true;
}
bool can_waiting(unsigned from) { return fifo[from].count != 0u; }
bool can_take_overrun(unsigned from)
{
    const bool was = fifo[from].overrun;
    fifo[from].overrun = false;
    return was;
}
can_events_t can_events(void)
{
    can_events_t events = happened;
    memset(&happened, 0, sizeof(happened));
    for(uint32_t i = 0u; i < 2u; i++)
    {
        if(can_waiting(i)) events.waiting |= (uint8_t)(1u << i);
        if(can_take_overrun(i)) events.overrun |= (uint8_t)(1u << i);
    }
    return events;
}
uint8_t can_error_type(void) { return 0u; }
void can_hold_results(bool hold) { (void)hold; }

/* ------------------------------------------------------- time and the watchdog */

static uint64_t fed_at;

uint64_t sim_hw_next(void)
{
    uint64_t at = uart3.sent_at;
    if(type_at < at) at = type_at;
    if(flow_at < at) at = flow_at;
    return at;
}
void sim_hw_run(void)
{
    if(((uart3.sent_at <= sim_now) || (type_at <= sim_now)) && !irq_off[USART3_IRQn]) USART3_IRQHandler();
    if(flow_at <= sim_now)
    {
        flow_at += 1000000u / FLOW_HZ;
        TIM5_IRQHandler();
    }
}
void sim_time_moved(void)
{
    DWT->CYCCNT = (uint32_t)(sim_now * 216u);
    TIM7->CNT = (uint32_t)(sim_now % 1000u);
    if(IWDG->KR != 0u)          /* started or refreshed */
    {
        IWDG->KR = 0u;
        const uint32_t gap = (uint32_t)((sim_now - fed_at) / 1000u);
        if(S.watchdog_on && (gap > S.longest_feed_ms)) S.longest_feed_ms = gap;
        S.watchdog_on = true;
        fed_at = sim_now;
    }
    else if(S.watchdog_on && ((sim_now - fed_at) > (ECU_WATCHDOG_MS * 1000ull))) stop("the watchdog was not refreshed");
}

/* platform/health/chip_supply.c drives the ADC's registers directly, only its sums are built. */
void chip_supply_init(void) { }
void chip_supply_sample(void) { }
void chip_supply_watch(void) { }
chip_supply_t chip_supply_get(void) { return (chip_supply_t){ .valid = true, .supply_mv = 3300u, .temp_deci_c = 350 }; }

/* The stack of a PC program says nothing about the board's. */
uint32_t call_stack_read(void *task, uint32_t sp, uint32_t *address, uint32_t most) { (void)task; (void)sp; (void)address; (void)most; return 0u; }
const crash_flash_t *crash_flash(void) { return NULL; }
uint32_t crash_image_crc(void) { return 0u; }

/* -------------------------------------------------------------------- start-up */

static void map(uintptr_t from, size_t size)
{
    if(mmap((void *)from, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED | MAP_NORESERVE, -1, 0) == MAP_FAILED)
    {
        perror("mmap");
        exit(2);
    }
}
void ecu_board_power_on(void)
{
    map(0x08000000u, 0x200000u);        /* flash */
    map(0x1FF0F000u, 0x1000u);          /* serial number and factory settings */
    map(0x40000000u, 0x20100000u);      /* peripherals */
    map(0xE0000000u, 0x100000u);        /* the processor's own */
    memset((void *)0x08000000u, 0xFF, 0x200000u);
    RCC->CSR = RCC_CSR_PORRSTF | RCC_CSR_LSIRDY;
    sd_sim_reset();
    sd_sim.status = true;
    format_card();
}
void ecu_board_start(void)
{
    app.reset_cause = RCC->CSR;
    app_create();
    ecu_watchdog_init();
    take_direct_writes();
}
