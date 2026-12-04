/* SPDX-License-Identifier: MPL-2.0
 * TD-3-AM Authentic Analog Bass Line DSP Engine (VCO, Diode Ladder VCF, MEG/Accent, DS-1 Distortion).
 * Compiled at -O2; single-precision float only (no double, no libm). */
#pragma once
#include <stdint.h>
#include "td3_state.h"

/* Complete per-voice DSP state */
typedef struct {
    /* VCO state */
    float    phase;                      /* 0..1 main saw/square phase */
    float    sub_phase;                  /* 0..1 -1 oct sub-oscillator phase */
    float    pitch_cur;                  /* Current MIDI note (float, smoothed by RC slide) */
    float    pitch_target;               /* Target MIDI note (float) */
    float    slide_coeff;                /* RC filter coeff for 303 slide (~60ms tau) */
    float    sqr_hp_z;                   /* Coupling capacitor state for authentic 303 square droop */
    float    sqr_lp_z;                   /* Gentle edge-rounding LPF on square wave */

    /* Envelopes & Accent ("Gimmick" C13 circuit) */
    float    meg;                        /* Main Envelope Generator (exponential decay) */
    float    vca;                        /* VCA envelope */
    float    accent_env;                 /* Accent pulse (fast attack, ~70ms decay) */
    float    accent_c13;                 /* C13 "wow" accumulator capacitor (builds on consecutive accents) */
    uint8_t  gate;                       /* Current gate state */
    uint8_t  accent;                     /* Current step accent flag */
    uint8_t  sliding;                    /* Current slide flag */
    uint8_t  rsv;

    /* 4-Pole Coupled Diode Ladder Filter state (2x oversampled @ 88.2 kHz) */
    float    vcf_in_hp;                  /* Pre-filter ~60Hz HPF state */
    float    vcf_fb_hp;                  /* Feedback path ~160Hz HPF state (essential 303 squelch!) */
    float    s1, s2, s3, s4;             /* 4 trapezoidal integrator states */
    float    dc_x1, dc_y1;               /* Post-filter DC blocker */

    /* Behringer TD-3 Onboard Distortion (Boss DS-1 topology, 2x oversampled) */
    float    ds_hp1;                     /* Pre-clip ~80Hz HPF */
    float    ds_mid_z;                   /* Pre-clip mid-focus shelf */
    float    ds_tone_lp;                 /* Passive tone stack LP branch stage 1 */
    float    ds_tone_lp2;                /* Passive tone stack LP branch stage 2 */
    float    ds_tone_hp;                 /* Passive tone stack HP branch (~1150Hz) */
    float    ds_out_dc_x, ds_out_dc_y;   /* Post-distortion DC blocker */

    /* Parameter smoothing (click-free knob & master changes) */
    float    sm_cutoff;
    float    sm_res;
    float    sm_envmod;
    float    sm_decay;
    float    sm_accent;
    float    sm_dist_drive;
    float    sm_dist_tone;
    float    sm_dist_level;
    float    sm_master;
    float    sm_dist_mix;                /* Smooth clickless bypass when flipping DIST switch */
    float    aftertouch_target;          /* Live key pressure 0..1 -> expressive VCF cutoff open */
    float    sm_aftertouch;
    float    riser_target;               /* Live Acid Drop macro (SEL+PLAY) 0..1 -> tension build */
    float    sm_riser;

    /* Live oscilloscope trigger & capture */
    uint32_t scope_pos;
    uint32_t scope_div;
    float    scope_prev;
    uint8_t  scope_armed;
    uint8_t  scope_capturing;
    uint16_t scope_wait;
} td3_dsp_t;

void td3_dsp_init(td3_dsp_t *d);
void td3_dsp_reset(td3_dsp_t *d);

/* Trigger a note.
 *   note:       MIDI note number (e.g. 36 = C2)
 *   accent:     1 = accented note (shortens MEG decay to 200ms, kicks C13 sweep & VCA boost!)
 *   slide_from: 1 = legato slide from previous note (NO envelope retrigger, 60ms RC pitch glide!) */
void td3_dsp_note_on(td3_dsp_t *d, int32_t note, uint8_t accent, uint8_t slide_from);
void td3_dsp_note_off(td3_dsp_t *d);

/* Render n stereo frames of 24-bit audio into lr[] (interleaved L, R).
 * Hot DSP path compiled at -O2 (and placed in .app_ram via PLAT_RAM_CODE on device). */
void td3_dsp_render(td3_dsp_t *d, const td3_settings_t *cfg, td3_meter_t *meter,
                    int32_t *lr, uint32_t n, float master_gain);
