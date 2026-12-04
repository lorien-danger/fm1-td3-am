/* SPDX-License-Identifier: MPL-2.0
 * TD-3-AM Custom Firmware for M-VAVE FM-1
 * Platform contract header (included by fm1-base device/unity.c and host/plat_host.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "TD-3-AM"
#define APP_TAGLINE "ANALOG BASS LINE"
#define APP_SPLASH_RGB RGB(250, 184, 10)
#define APP_SPLASH                       /* Custom yellow TD-3-AM Acid Smiley boot splash! */
#define APP_BLOCK 256u                   /* 5.8 ms audio block @ 44.1 kHz (sequencer is sample-accurate inside!) */
#define APP_CANVAS_PX (240u * 120u)      /* 240x120 strip canvas = 57.6 KB in pool; 2 bands = full 240x240 */
#define APP_TOUCH                        /* Velocity-sensitive keys (hard hit = auto ACCENT!) */
#define APP_BLE_AT_BOOT (!td3_ble_off()) /* Bluetooth MIDI at boot follows user setting */

int td3_ble_off(void);

/* Persistent A/B flash store objects (all 4 KiB-aligned pairs in valid FM-1 flash regions):
 *   OBJ_SETTINGS: patch, knobs, distortion, sync, MIDI, global settings (~64 B)
 *   OBJ_BANK:     64 patterns (Groups I..IV x 1A..8B) + 7 tracks (2564 B <= 3840 B max)
 *   OBJ_PANEL:    FM-1 hardware panel calibration (at standard 0xDC000 offset)
 *   OBJ_BLE:      Bluetooth MIDI address & pairing (at standard 0xDE000 offset) */
enum { OBJ_SETTINGS, OBJ_BANK, OBJ_PANEL, OBJ_BLE, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xD8000u, 0xDC000u, 0xDE000u}

/* Companion USB file access (backup/restore patch & 64-pattern bank from a computer!) */
#define APP_FILE_OBJS { \
    {OBJ_SETTINGS, PLAT_FK_SETTINGS, PLAT_FF_READ | PLAT_FF_WRITE, "patch"}, \
    {OBJ_BANK,     PLAT_FK_PRESET,   PLAT_FF_READ | PLAT_FF_WRITE, "patterns"} \
}
int  app_file_busy(void);
void app_file_changed(uint32_t obj);

/* Core fm1-base platform hooks */
void app_init(void);
void app_splash(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

/* Host simulator automated test assertions ("expect WHAT VALUE") */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
