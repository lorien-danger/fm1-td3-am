/* SPDX-License-Identifier: MPL-2.0
 * TD-3-AM Yellow Acid Front-Panel UI Renderer (240x240 ST7789 RGB565).
 * Includes the living reactive Acid Smiley, full-screen Rave visualizer,
 * animated power-on wake-up, and playable Acid Simon 303 light-up memory game. */
#pragma once
#include <stdint.h>
#include "td3_state.h"
#include "td3_seq.h"

/* Transient Smiley expression overrides (0 = automatic live audio/DSP expression) */
enum {
    TD3_EXPR_AUTO  = 0,
    TD3_EXPR_WINK  = 1,                  /* Waveform flip / boot ready wink */
    TD3_EXPR_HAPPY = 2,                  /* SAVE / Simon round cleared (^ ^) */
    TD3_EXPR_DIZZY = 3,                  /* RAND acid shuffle / Simon miss (X X) */
    TD3_EXPR_SHOCK = 4                   /* Acid Drop release / huge hit */
};

/* Acid Simon 303 mini-game states */
enum {
    TD3_SIMON_WATCH = 0,                 /* Computer plays glowing acid phrase */
    TD3_SIMON_PLAY  = 1,                 /* Player repeats on first 8 white keys */
    TD3_SIMON_WIN   = 2,                 /* Round cleared celebration */
    TD3_SIMON_FAIL  = 3                  /* Missed note -> comic 303 pitch drop */
};

/* Transient hardware LED celebration/feedback effects */
enum {
    TD3_LED_FX_NONE   = 0,
    TD3_LED_FX_RAND   = 1,               /* Sparkling acid scatter on ARP/RAND */
    TD3_LED_FX_SAVE   = 2,               /* Center-outward golden wave on SAVE */
    TD3_LED_FX_DIST   = 3,               /* Red/bright panel burst on DIST toggle */
    TD3_LED_FX_DROP   = 4,               /* All-keys strobe flash on Acid Drop */
    TD3_LED_FX_WIN    = 5                /* Rainbow-like wave sweep on Simon win */
};

/* UI transient state (active screen, living Smiley, micro-interactions, Acid Simon) */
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

    /* Living Acid Smiley physics & expressions */
    int16_t  eye_x, eye_y;               /* Current smooth gaze (-100..+100) */
    int16_t  eye_tx, eye_ty;             /* Target gaze (-100..+100) */
    uint32_t gaze_until;                 /* Return gaze to center after this time */
    uint32_t next_blink_ms;              /* Next natural spontaneous blink */
    uint32_t blink_until;                /* Eyelids closed until */
    uint32_t last_input_ms;              /* Idle timer for sleepy chill mode */
    uint8_t  expr_override;              /* TD3_EXPR_* */
    uint32_t expr_until;
    uint8_t  shades_on;                  /* Easter egg: 1988 Acid House Shades (B-) */
    uint8_t  aftertouch;                 /* Current max held key pressure (0..127) */
    uint8_t  riser_active;               /* 1 while holding SEL+PLAY Acid Drop macro */
    uint8_t  riser_pct;                  /* 0..100 visual charge */
    uint32_t spark_until;                /* Radial comic acid sparks around Smiley */

    /* Smooth mechanical slide-switch travel (0..8) */
    uint8_t  wave_anim;
    uint8_t  dist_anim;

    /* Animated power-on wake-up splash */
    uint32_t boot_start_ms;
    uint32_t boot_until;                 /* 0 = finished, >0 = active wake-up animation */
    uint8_t  boot_step;                  /* 3-note 303 wake-up chime progress */

    /* Hardware LED micro-interaction effects */
    uint8_t  fx_led_mode;                /* TD3_LED_FX_* */
    uint32_t fx_led_start;
    uint32_t fx_led_until;
    uint16_t knob_bar_val;               /* 0..1000 value bar on 11 black keys */
    uint32_t knob_bar_until;

    /* Acid Simon 303 Light-Up Key Memory Game */
    uint8_t  simon_state;                /* TD3_SIMON_* */
    uint8_t  simon_seq[16];              /* 0..7 (8 C-minor acid white keys) */
    uint8_t  simon_len;                  /* Active phrase length (3..16) */
    uint8_t  simon_pos;                  /* Current step in WATCH or PLAY */
    uint8_t  simon_score;                /* Rounds cleared this run */
    uint8_t  simon_best;                 /* Best rounds cleared this session */
    uint8_t  simon_lit;                  /* Currently highlighted pad (0..7, 0xFF=none) */
    uint32_t simon_timer;                /* Next playback / transition timestamp */
    uint32_t simon_lit_until;

    /* Rapid HOME-tap Easter egg detector (5x fast taps -> Acid Shades!) */
    uint8_t  home_tap_count;
    uint32_t home_tap_ms;
} td3_ui_t;

void td3_ui_init(td3_ui_t *u);
void td3_ui_toast(td3_ui_t *u, const char *a, const char *b, uint32_t now_ms);
void td3_ui_gaze(td3_ui_t *u, int16_t tx, int16_t ty, uint32_t now_ms);
void td3_ui_expr(td3_ui_t *u, uint8_t expr, uint32_t dur_ms, uint32_t now_ms);
void td3_ui_spark(td3_ui_t *u, uint32_t dur_ms, uint32_t now_ms);
void td3_ui_led_fx(td3_ui_t *u, uint8_t mode, uint32_t dur_ms, uint32_t now_ms);
void td3_ui_draw_splash(void);
void td3_ui_draw(td3_ui_t *u, const td3_settings_t *cfg, const td3_bank_t *bank,
                 const td3_seq_t *seq, const td3_meter_t *meter, uint32_t now_ms);
