/* SPDX-License-Identifier: MPL-2.0
 * TD-3-AM 16-Step Acid Sequencer, Pattern Bank, Track Chain, Randomizer & Live Mono Synth Logic. */
#pragma once
#include <stdint.h>
#include "td3_state.h"
#include "td3_dsp.h"

/* MIDI output callback invoked by sequencer on step/clock events */
typedef void (*td3_midi_tx_fn)(uint32_t pkt);

typedef struct {
    /* Transport state */
    uint8_t  playing;                    /* 1 = running */
    uint8_t  mode;                       /* TD3_MODE_* */
    uint8_t  cur_step;                   /* Currently playing step 0..15 */
    uint8_t  edit_step;                  /* Currently selected step in SEQ editor 0..15 */
    uint8_t  cur_pat;                    /* Active pattern index 0..63 */
    uint8_t  queued_pat;                 /* Queued next pattern (0xFF = none) */
    uint8_t  chain_ab;                   /* 0 = single section, 1 = auto alternate A+B */
    uint8_t  track_pos;                  /* Current bar index inside active track */
    uint8_t  beat_led;                   /* >0 countdown for red tempo beat LED above Smiley */
    uint8_t  bar_led;                    /* 1 on beat 1 (downbeat flash) */
    uint8_t  dirty;                      /* 1 if bank/settings modified since last SAVE */
    uint8_t  ext_clock_active;           /* 1 if locked to external MIDI 0xF8 clock */

    /* Sample-accurate internal timing (44.1 kHz) */
    float    sample_accum;               /* Sample counter within current step */
    float    step_samples;               /* Exact length of current step in samples */
    uint32_t gate_samples;               /* Gate-off sample position within current step */
    uint8_t  gate_sent_off;              /* 1 if note-off already triggered for this step */
    uint8_t  prev_step_slide;            /* 1 if previous step had SLIDE flag */
    uint8_t  midi_clock_div;             /* 0..5 sub-ticks per 16th note (24 PPQN = 6 ticks/16th) */
    float    clock_accum;                /* Sample counter for 24 PPQN MIDI clock out */
    uint32_t ext_tick_count;             /* External MIDI 0xF8 ticks received */
    uint32_t ext_samples_since_tick;     /* Timeout detector for external clock */
    float    ext_step_est;               /* Estimated samples/step from external clock */

    /* Active MIDI output note tracking (clean note-offs, no stuck notes!) */
    int32_t  midi_out_note;              /* -1 if none */

    /* Live keyboard monophonic stack (supports authentic 303 legato slide!) */
    int8_t   live_stack[8];              /* Held MIDI notes in press order */
    uint8_t  live_count;
    uint8_t  live_rec_armed;             /* 1 when REC active during playback */

    /* Clipboard for Copy / Paste pattern */
    td3_pattern_t clipboard;
    uint8_t  has_clipboard;

    /* Deterministic PRNG state for RAND acid generator */
    uint32_t rng;
} td3_seq_t;

/* Initialize sequencer, default settings, and 64-pattern factory bank */
void td3_settings_defaults(td3_settings_t *cfg);
void td3_bank_factory_init(td3_bank_t *bank);
void td3_seq_init(td3_seq_t *seq);

/* Transport controls */
void td3_seq_start(td3_seq_t *seq, td3_dsp_t *dsp, const td3_settings_t *cfg,
                   const td3_bank_t *bank, td3_midi_tx_fn tx);
void td3_seq_stop(td3_seq_t *seq, td3_dsp_t *dsp, const td3_settings_t *cfg, td3_midi_tx_fn tx);

/* Advance sequencer sample-accurately across n frames while rendering DSP!
 * Splits audio blocks right at exact step & gate boundaries for < 0.02 ms timing! */
void td3_seq_process_audio(td3_seq_t *seq, td3_dsp_t *dsp, const td3_settings_t *cfg,
                           const td3_bank_t *bank, td3_meter_t *meter,
                           int32_t *lr, uint32_t n, float master_gain, td3_midi_tx_fn tx);

/* External MIDI input handler (notes, CC knobs, 0xF8 clock, 0xFA/0xFC transport) */
void td3_seq_midi_in(td3_seq_t *seq, td3_dsp_t *dsp, td3_settings_t *cfg,
                     const td3_bank_t *bank, uint32_t pkt, int port, td3_midi_tx_fn tx);

/* Live keyboard / Pitch-Mode / Time-Mode key press & release */
void td3_seq_live_key_on(td3_seq_t *seq, td3_dsp_t *dsp, const td3_settings_t *cfg,
                         td3_bank_t *bank, int32_t midi_note, uint8_t vel, td3_midi_tx_fn tx);
void td3_seq_live_key_off(td3_seq_t *seq, td3_dsp_t *dsp, const td3_settings_t *cfg,
                          int32_t midi_note, td3_midi_tx_fn tx);

/* Pattern editing & TD-3 utilities */
void td3_seq_select_pattern(td3_seq_t *seq, td3_settings_t *cfg, uint8_t pat_idx);
void td3_seq_randomize(td3_seq_t *seq, td3_bank_t *bank, uint8_t pat_idx, uint8_t scale);
void td3_seq_clear_pattern(td3_bank_t *bank, uint8_t pat_idx);
void td3_seq_copy_pattern(td3_seq_t *seq, const td3_bank_t *bank, uint8_t pat_idx);
void td3_seq_paste_pattern(td3_seq_t *seq, td3_bank_t *bank, uint8_t pat_idx);
void td3_seq_transpose_pattern(td3_bank_t *bank, uint8_t pat_idx, int32_t semitones);

/* Helper: format pattern name like "I-1A" .. "IV-8B" */
void td3_pat_label(uint8_t pat_idx, char *out);
const char *td3_scale_name(uint8_t scale);
const char *td3_sync_name(uint8_t sync);
const char *td3_mode_name(uint8_t mode);
