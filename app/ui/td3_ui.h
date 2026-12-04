/* SPDX-License-Identifier: MPL-2.0
 * TD-3-AM Yellow Acid Front-Panel UI Renderer (240x240 ST7789 RGB565). */
#pragma once
#include <stdint.h>
#include "td3_state.h"
#include "td3_seq.h"

/* UI transient state (active screen, toast overlay, active knob highlight, menu scroll) */
typedef struct {
    uint8_t  view;                       /* TD3_VIEW_* */
    uint8_t  glo_cursor;                 /* Selected row in Global/Track menu */
    uint8_t  dirty_mask;                 /* Bit 0: top half, Bit 1: bottom half, 3: full */
    uint8_t  active_knob;                /* 0..6 recently turned knob (0xFF = none) */
    uint32_t active_knob_until;          /* plat_ms() timestamp */
    char     toast_a[22];
    char     toast_b[22];
    uint32_t toast_until;
    uint32_t last_scope_seq;
} td3_ui_t;

void td3_ui_init(td3_ui_t *u);
void td3_ui_toast(td3_ui_t *u, const char *a, const char *b, uint32_t now_ms);
void td3_ui_draw_splash(void);
void td3_ui_draw(td3_ui_t *u, const td3_settings_t *cfg, const td3_bank_t *bank,
                 const td3_seq_t *seq, const td3_meter_t *meter, uint32_t now_ms);
