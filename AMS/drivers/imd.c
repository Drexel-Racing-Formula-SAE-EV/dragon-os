/*
*   imd.c
*   Created: 2/5/2024
*   Author: Mahad Faisal* (current implementation, 2026)
*   First version by: Brendan Hoag
*   Purpose: Device driver for IR151-3204 ground fault monitoring system
*   datasheet: https://www.benderinc.com/products/ground-fault-monitoring-ungrounded/isometer-ir155-03-04-series/
*/
#include "drivers/imd.h"

static int imd_fail_closed(imd_t *dev)
{
    if(dev != NULL)
    {
        dev->ret = 1;
        dev->OK_HS = false;
        dev->status = IMD_UNKNOWN;
        dev->duty = 0.0f;
        dev->freq = 0.0f;
    }
    return 1;
}

void imd_init(imd_t *dev, const pulse_in_pin_t *pin, uint32_t clock_hz, GPIO_TypeDef *status_port, uint16_t status_pin)
{
    if(dev == NULL)
    {
        return;
    }

    dev->status_port = status_port;
    dev->status_pin = status_pin;
    /* Fail closed until both the digital status and PWM/status channel have
     * been read successfully.  Dummy "healthy" values can make an unconnected
     * or uninitialized IMD look valid to the safety supervisor. */
    (void)imd_fail_closed(dev);
    (void)pulse_in_start(&dev->pulse, pin, clock_hz);
}

int imd_read_at(imd_t *dev, uint32_t now)
{
    if((dev == NULL) || (dev->status_port == NULL))
    {
        return imd_fail_closed(dev);
    }

    /* Needs a real capture that is not older than two slow (10 Hz) PWM periods. */
    const pulse_in_value_t pulse = pulse_in_read(&dev->pulse, now);
    if(pulse.state != PULSE_OK)
    {
        return imd_fail_closed(dev);
    }

    dev->OK_HS = HAL_GPIO_ReadPin(dev->status_port, dev->status_pin);
    dev->duty = pulse.high_percent;
    dev->freq = pulse.hz;

    /* Preserve the existing frequency-to-status interpretation, but reject
     * values outside the defined status range instead of publishing an
     * arbitrary enum value.  The mapping still needs hardware validation.
     * The range check also keeps the float-to-int conversion defined. */
    const float rounded_status = 0.5f + (dev->freq / 10.0f);
    if(!(rounded_status < ((float)IMD_GROUND_FAULT + 1.0f)))
    {
        return imd_fail_closed(dev);
    }
    dev->status = (imd_status_t)(int)rounded_status;
    dev->ret = 0;
    return 0;
}

int imd_read(imd_t *dev)
{
    return imd_read_at(dev, HAL_GetTick());
}
