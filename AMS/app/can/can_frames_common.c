/**
 * @file can_frames_common.c
 * @author Mahad Faisal* (current implementation, 2026)
 * @note First version by Cole Bardin (cab572@drexel.edu)
 * @brief helpers that two or more of the CAN frame files use
 * @version 0.1
 * @date 2024-03-25
 *
 * @copyright Copyright (c) 2023
 *
 */

#include "app/can/can_frames_internal.h"
#include "platform/lib/num.h"

#include <math.h>

bool can_temperature_fresh(const app_data_t *data)
{
    taskENTER_CRITICAL();
    bool fresh = ams_temperature_authority_fresh(data, osKernelGetTickCount());
    taskEXIT_CRITICAL();
    return fresh;
}

HAL_StatusTypeDef canbus_send(canbus_device_t *canbus,
                              uint32_t ide,
                              uint32_t id,
                              const uint8_t payload[8])
{
    if((canbus == NULL) || (payload == NULL))
    {
        return HAL_ERROR;
    }
    /* DER26-CAN-V4: encoding is task-side only. Physical bxCAN serialization
     * is owned by the asynchronous TX pump and mailbox-complete callbacks. */
#if AMS_HOST_TEST
    /* Legacy host tests exercise individual static packet encoders without a
     * scheduler build context. Keep that test-only escape hatch out of target
     * firmware so production code can never bypass the asynchronous service. */
    if(!canbus->tx_builder.active)
    {
        if(!canbus->initialized) return HAL_ERROR;
        const uint8_t busy = can_busy();
        can_frame_t frame = { .id = id, .dlc = DATALEN, .ext = ide == CAN_ID_EXT };
        memcpy(frame.data, payload, DATALEN);
        for(uint8_t i = 0u; i < CAN_MAILBOXES; i++)
        {
            if((busy & (1u << i)) == 0u)
            {
                return can_send(i, &frame) ? HAL_OK : HAL_ERROR;
            }
        }
        return HAL_TIMEOUT;
    }
#endif
    return canbus_tx_build_append(canbus, ide, id, payload);
}

uint16_t sat_u16_scaled(float x, float scale)
{
    if(!isfinite(x) || x <= 0.0f)
    {
        return 0u;
    }

    x *= scale;
    if(x >= 65535.0f)
    {
        return 65535u;
    }

    return (uint16_t)(x + 0.5f);
}

int16_t sat_i16_scaled(float x, float scale)
{
    if(!isfinite(x))
    {
        return 0;
    }

    x *= scale;
    if(x >= 32767.0f)
    {
        return INT16_MAX;
    }
    if(x <= -32768.0f)
    {
        return INT16_MIN;
    }

    return (int16_t)((x >= 0.0f) ? (x + 0.5f) : (x - 0.5f));
}

uint8_t sat_u8_u32(uint32_t x)
{
    return (x > 255u) ? 255u : (uint8_t)x;
}

void canbus_record_tx_class(uint32_t *attempt_count,
                            uint32_t *failure_count,
                            HAL_StatusTypeDef status)
{
    sat_count(attempt_count);
    if(status != HAL_OK)
    {
        sat_count(failure_count);
    }
}
