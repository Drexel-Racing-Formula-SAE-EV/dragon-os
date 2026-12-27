/*
 * dfu_app.h - what the application does for the bootloader (dfu_shared.h): say that this image runs
 * well, tell which one it is, and restart into the bootloader.
 *
 * Each board decides itself when it is healthy and when a restart is allowed. Only in builds with
 * the bootloader: without it there is no image header to read.
 * Author: Mahad Faisal* (2026)
 */
#ifndef DFU_APP_H
#define DFU_APP_H
#include "platform/boot/dfu_shared.h"

#define DFU_HEALTHY_MS 5000u    /* a new image must have run this long */

/* One task, again and again. ran_ms: since the start. healthy: the tasks run, whatever the car
 * says, because a pedal or a low cell must not bring the old image back. mpu_guards_flash: the
 * memory protection keeps the flash read only, so it is off for the one word that is written. */
void dfu_app_poll(uint32_t ran_ms, bool healthy, bool mpu_guards_flash);

uint32_t dfu_app_crc(void);
bool dfu_app_confirmed(void);
/* "DFU-ID board:1 boot:4 ...", which Tools/flash reads. */
int dfu_app_id_line(char *out, size_t size, uint32_t board);
const char *dfu_app_last_update(void);

/* Outputs safe first. Does not come back. */
void dfu_app_enter_bootloader(void);
#endif
