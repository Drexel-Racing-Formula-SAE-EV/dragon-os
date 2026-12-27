/* ecu_dfu.c - see ecu_dfu.h and dfu_app.h. Author: Mahad Faisal* (2026) */
#include <stdio.h>
#include <string.h>
#include "app/update/ecu_dfu.h"
#include "platform/boot/dfu_app.h"
#include "app/update/ecu_ams_flash.h"

void ecu_dfu_image_text(char *out, size_t size)
{
#if ECU_USB_BOOT
    const dfu_header_t *const h = (const dfu_header_t *)DFU_APP_SLOT;
    (void)snprintf(out, size, "crc=%08lX version=%.35s",
                   (unsigned long)h->payload_crc, h->version);
#else
    (void)snprintf(out, size, "no bootloader");
#endif
}

void ecu_dfu_poll(app_data_t *data)
{
#if ECU_USB_BOOT
#if !ECU_ENABLE_IWDG
    watchdog_feed_any(); /* started by the bootloader for a new image */
#endif
    /* Car faults are not part of it: a pedal must not roll back firmware. */
    dfu_app_poll(HAL_GetTick(), !data->startup_fault && !data->can_start_pending && !data->task_heartbeat_fault,
                 ECU_LOGGER_CONTAINED != 0);
#else
    (void)data;
#endif
}

int ecu_dfu_cmd(app_data_t *data, int argc, char *argv[])
{
    cli_t *const cli = &data->board.cli;
    static char line[160];
#if ECU_USB_BOOT
    if((argc == 2) && !strcmp(argv[1], "id"))
    {
        (void)dfu_app_id_line(line, sizeof(line), DFU_BOARD_ECU);
        cli_printline(cli, line);
        snprintf(line, sizeof(line), "last update: %s", dfu_app_last_update());
        cli_printline(cli, line);
        return 0;
    }
    if(argc == 1)
    {
        if(ecu_update_refused(data))
        {
            return 1;
        }
        ecu_update_close_log(cli);
        if(ecu_update_refused(data))
        {
            return 1;
        }
        cli_printline(cli, "DFU-ENTER: outputs off, restarting into the bootloader (60 s)");
        (void)cli_flush(cli);
        vTaskSuspendAll();
        ecu_force_safe_outputs();
        dfu_app_enter_bootloader();
    }
#else
    if((argc == 2) && !strcmp(argv[1], "id"))
    {
        snprintf(line, sizeof(line), "DFU-ID board:2 boot:0 crc:00000000 confirmed:1 version:no bootloader");
        cli_printline(cli, line);
        return 0;
    }
    if(argc == 1)
    {
        cli_printline(cli, "No USB bootloader in this build: install DER26-ECU-first-install.bin once by ST-LINK.");
        return 1;
    }
#endif
    cli_printline(cli, "Usage: dfu | dfu id");
    return 1;
}
