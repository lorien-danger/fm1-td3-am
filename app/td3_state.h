/* SPDX-License-Identifier: MPL-2.0
 * TD-3-AM Custom Firmware for M-VAVE FM-1
 * Shared synth patch, 64-pattern bank, 7-track chain, and UI state definitions. */
#pragma once
#include <stdint.h>

#define TD3_MAGIC_PATCH 0x33445431u      /* "TD31" */
#define TD3_MAGIC_BANK  0x33424E31u      /* "TB31" */

#define TD3_NUM_GROUPS   4u              /* Pattern Groups I..IV */
#define TD3_NUM_PATS_GRP 16u             /* Patterns 1A..8B (16 per group = 64 total) */
#define TD3_NUM_PATTERNS 64u
#define TD3_MAX_STEPS    16u
#define TD3_NUM_TRACKS   7u              /* Tracks 1..7 just like real TD-3 */
#define TD3_TRACK_LEN    32u

/* Step flags (packed into 1 byte) */
#define TD3_SF_ACCENT    0x01u
#define TD3_SF_SLIDE     0x02u
#define TD3_SF_TIE       0x04u           /* Continue previous note without retrigger */
#define TD3_SF_REST      0x08u           /* Silent step */

/* Clock / Sync sources (matches TD-3 front panel silkscreen: INT / MIDI / USB) */
enum {
    TD3_SYNC_INT  = 0,
    TD3_SYNC_MIDI = 1,                   /* TRS MIDI IN */
    TD3_SYNC_USB  = 2,                   /* USB MIDI */
    TD3_SYNC_BLE  = 3,                   /* Bluetooth MIDI */
    TD3_SYNC_AUTO = 4
};

/* Operating modes (mirrors TD-3 MODE rotary knob + modern Grid edit) */
enum {
    TD3_MODE_PAT_PLAY   = 0,             /* Pattern Play (live tweak & pattern launch) */
    TD3_MODE_PAT_GRID   = 1,             /* Fast 16-step visual Grid Editor */
    TD3_MODE_PITCH_WR   = 2,             /* Classic TD-3 Pitch Mode write */
    TD3_MODE_TIME_WR    = 3,             /* Classic TD-3 Time Mode write */
    TD3_MODE_TRACK_PLAY = 4              /* Track Mode (chained patterns) */
};

/* Top-level UI Screens */
enum {
    TD3_VIEW_MAIN  = 0,                  /* HOME: Yellow TD-3-AM VCO/VCF + Living Smiley faceplate */
    TD3_VIEW_DIST  = 1,                  /* FX:   DS-1 Distortion + Tone + Level + Live Scope */
    TD3_VIEW_SEQ   = 2,                  /* SEQ:  Pitch / Time / 16-Step Editor */
    TD3_VIEW_GLO   = 3,                  /* GLO:  Track / Pattern Group / Sync / MIDI / System */
    TD3_VIEW_RAVE  = 4,                  /* SEL+HOME: Giant Living Acid Smiley Visualizer */
    TD3_VIEW_SIMON = 5                   /* SEL+GLO:  Acid Simon 303 Light-Up Key Memory Game */
};

/* Randomizer musical scales */
enum {
    TD3_SCALE_ACID_MIN = 0,              /* Minor + b2/b5 acid tension */
    TD3_SCALE_MINOR    = 1,              /* Natural minor */
    TD3_SCALE_PHRYGIAN = 2,              /* Phrygian dark acid */
    TD3_SCALE_DORIAN   = 3,              /* Funky acid dorian */
    TD3_SCALE_PENTA    = 4,              /* Minor pentatonic */
    TD3_SCALE_MAJOR    = 5,              /* Acid major */
    TD3_NUM_SCALES     = 6
};

/* Single sequencer step (2 bytes) */
typedef struct {
    uint8_t note;                        /* MIDI note 24..72 (C1..C5); base C2 = 36 */
    uint8_t flags;                       /* TD3_SF_* */
} td3_step_t;

/* Single 16-step pattern (36 bytes) */
typedef struct {
    td3_step_t steps[TD3_MAX_STEPS];     /* 32 bytes */
    uint8_t length;                      /* 1..16 (12 when triplet mode enabled) */
    uint8_t triplet;                     /* 0 = 16th notes (4/4), 1 = triplets (3/4) */
    uint8_t swing;                       /* 0..50 (0 = straight, 50 = heavy swing) */
    uint8_t rsv;
} td3_pattern_t;

/* Track pattern chain (36 bytes) */
typedef struct {
    uint8_t pats[TD3_TRACK_LEN];         /* Pattern indices 0..63 */
    uint8_t length;                      /* 1..32 bars */
    uint8_t rsv[3];
} td3_track_t;

/* All front-panel TD-3-AM synth & global parameters (persisted in OBJ_SETTINGS) */
typedef struct {
    uint32_t magic;
    /* Core TD-3 VCO / VCF / ENV knobs (0..1000 fixed range for fine smooth feel) */
    int16_t  tune;                       /* -1200..+1200 cents (0 = A440) */
    uint16_t cutoff;                     /* 0..1000 */
    uint16_t resonance;                  /* 0..1000 */
    uint16_t env_mod;                    /* 0..1000 */
    uint16_t decay;                      /* 0..1000 */
    uint16_t accent;                     /* 0..1000 */
    /* Distortion section (Behringer TD-3 onboard DS-1 circuit) */
    uint16_t dist_drive;                 /* 0..1000 (DISTORTION knob) */
    uint16_t dist_tone;                  /* 0..1000 (TONE knob) */
    uint16_t dist_level;                 /* 0..1000 (LEVEL knob) */
    uint8_t  dist_on;                    /* 0 = OFF, 1 = ON */
    /* VCO Waveform switch */
    uint8_t  waveform;                   /* 0 = SAW, 1 = SQUARE */
    /* Optional acid mod switches (all 0 = 100% pure stock TD-3-AM!) */
    uint8_t  mod_sub;                    /* 0..3: Sub-oscillator -1oct level (0 = OFF) */
    uint8_t  mod_overdrive;              /* 0..1: Pre-VCF overdrive boost */
    uint8_t  mod_accent_sweep;           /* 0..1: Extended accent sweep range */
    /* Transport, pattern & global settings */
    uint16_t bpm_x10;                    /* 400..2400 (40.0..240.0 BPM, default 1320 = 132.0) */
    uint8_t  pattern;                    /* Current pattern 0..63 (group*16 + pat*2 + section) */
    uint8_t  track;                      /* Current track 0..6 */
    int8_t   transpose;                  /* -12..+12 semitones pattern transpose */
    int8_t   kbd_octave;                 /* -2..+2 keyboard octave offset (default -1 => bass range) */
    uint8_t  sync_mode;                  /* TD3_SYNC_* */
    uint8_t  midi_ch;                    /* 0..15 (MIDI channel 1..16; 0 = Ch 1) */
    uint8_t  midi_out;                   /* 0 = OFF, 1 = ON (send sequencer/keys over MIDI) */
    uint8_t  rand_scale;                 /* TD3_SCALE_* */
    uint8_t  ble_off;                    /* 0 = BLE on, 1 = BLE off */
    uint8_t  accent_vel_thresh;          /* MIDI/key velocity threshold for auto-accent (default 100) */
    uint8_t  rsv[2];
} td3_settings_t;

/* Complete saved pattern & track bank (persisted in OBJ_BANK, 2564 bytes <= 3840 max!) */
typedef struct {
    uint32_t      magic;
    td3_pattern_t patterns[TD3_NUM_PATTERNS];  /* 64 * 36 = 2304 bytes */
    td3_track_t   tracks[TD3_NUM_TRACKS];      /* 7  * 36 =  252 bytes */
} td3_bank_t;

/* Live oscilloscope & telemetry shared between audio ISR and UI (lock-free) */
#define TD3_SCOPE_N 128u
typedef struct {
    int8_t   scope[TD3_SCOPE_N];         /* Downsampled post-distortion audio (-127..127) */
    uint32_t scope_seq;                  /* Incremented on each captured frame */
    float    env_level;                  /* Current filter envelope (0..1+) for live LED/visual */
    float    vca_level;                  /* Current VCA level (0..1+) */
    float    accent_charge;              /* Current C13 accent capacitor charge (0..1+) */
    float    cutoff_hz;                  /* Effective instantaneous VCF cutoff Hz */
    int32_t  current_note;               /* Playing MIDI note (-1 if silent) */
    uint8_t  accent_active;              /* 1 if current note is accented */
    uint8_t  slide_active;               /* 1 if sliding */
    uint8_t  gate_active;                /* 1 if gate high */
    uint8_t  clip_flash;                 /* 1 if distortion clipping hard */
} td3_meter_t;
