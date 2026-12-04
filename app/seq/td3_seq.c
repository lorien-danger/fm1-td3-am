/* SPDX-License-Identifier: MPL-2.0
 * TD-3-AM Sequencer, 64-Pattern Factory Bank, Track Chaining, Randomizer & MIDI Engine. */
#include "td3_seq.h"

/* MIDI packet constructors (USB-MIDI 32-bit format: byte0=CIN, byte1=status, byte2=d1, byte3=d2) */
static inline uint32_t midi_pkt3(uint8_t cin, uint8_t st, uint8_t d1, uint8_t d2)
{
    return (uint32_t)cin | ((uint32_t)st << 8) | ((uint32_t)d1 << 16) | ((uint32_t)d2 << 24);
}
static inline uint32_t midi_rt(uint8_t b)
{
    return 0x0Fu | ((uint32_t)b << 8);
}

static uint32_t rng_next(td3_seq_t *seq)
{
    uint32_t x = seq->rng ? seq->rng : 0x303ACED1u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    seq->rng = x;
    return x;
}

void td3_settings_defaults(td3_settings_t *cfg)
{
    uint32_t i;
    uint8_t *p = (uint8_t *)cfg;
    for (i = 0; i < sizeof(*cfg); i++)
        p[i] = 0;

    cfg->magic             = TD3_MAGIC_PATCH;
    cfg->tune              = 0;          /* A440 */
    cfg->cutoff            = 340;        /* Classic warm starting acid cutoff */
    cfg->resonance         = 740;        /* Liquid squelch ready! */
    cfg->env_mod           = 720;        /* Juicy sweep */
    cfg->decay             = 360;        /* Snappy acid decay */
    cfg->accent            = 760;        /* Punchy C13 accent bite */
    cfg->dist_drive        = 620;        /* Crunchy DS-1 sweet spot */
    cfg->dist_tone         = 560;        /* Classic DS-1 mid-scoop */
    cfg->dist_level        = 680;        /* Matched level */
    cfg->dist_on           = 0;          /* Clean by default, 1 tap to shred! */
    cfg->waveform          = 0;          /* Sawtooth */
    cfg->mod_sub           = 0;          /* Pure stock TD-3-AM */
    cfg->mod_overdrive     = 0;
    cfg->mod_accent_sweep  = 0;
    cfg->bpm_x10           = 1320;       /* 132.0 BPM classic acid tempo */
    cfg->pattern           = 0;          /* Group I, Pattern 1A */
    cfg->track             = 0;          /* Track 1 */
    cfg->transpose         = 0;
    cfg->kbd_octave        = -1;         /* Keyboard starts at F2..G4 (classic bass line range!) */
    cfg->sync_mode         = TD3_SYNC_AUTO;
    cfg->midi_ch           = 0;          /* MIDI Ch 1 */
    cfg->midi_out          = 1;          /* Send MIDI notes & clock */
    cfg->rand_scale        = TD3_SCALE_ACID_MIN;
    cfg->ble_off           = 0;
    cfg->accent_vel_thresh = 100;
}

/* Helper to populate a pattern concisely from compact arrays */
static void load_pat(td3_pattern_t *p, uint8_t len, uint8_t triplet,
                     const uint8_t notes[16], const uint8_t flags[16])
{
    uint32_t i;
    p->length = len;
    p->triplet = triplet;
    p->swing = 0;
    p->rsv = 0;
    for (i = 0; i < TD3_MAX_STEPS; i++) {
        p->steps[i].note = notes[i];
        p->steps[i].flags = flags[i];
    }
}

void td3_bank_factory_init(td3_bank_t *bank)
{
    uint32_t i, s;
    const uint8_t A = TD3_SF_ACCENT, S = TD3_SF_SLIDE, T = TD3_SF_TIE, R = TD3_SF_REST;
    const uint8_t AS = (uint8_t)(A | S);

    /* Clear entire bank first */
    uint8_t *raw = (uint8_t *)bank;
    for (i = 0; i < sizeof(*bank); i++)
        raw[i] = 0;
    bank->magic = TD3_MAGIC_BANK;

    /* Default empty patterns: 16 steps of C2 rests */
    for (i = 0; i < TD3_NUM_PATTERNS; i++) {
        bank->patterns[i].length = 16;
        for (s = 0; s < TD3_MAX_STEPS; s++) {
            bank->patterns[i].steps[s].note = 36;
            bank->patterns[i].steps[s].flags = R;
        }
    }

    /* Group I, 1A: "ACID TRAX" - Classic Phuture hypnotic C-minor 303 bassline */
    {
        static const uint8_t N[16] = {36, 36, 48, 36, 39, 36, 43, 36, 36, 46, 48, 36, 43, 41, 39, 34};
        static const uint8_t F[16] = { A,  0, AS,  0,  S,  0,  A,  R,  A,  S, AS,  0,  0, AS,  S,  A};
        load_pat(&bank->patterns[0], 16, 0, N, F);
    }
    /* Group I, 1B: "HIGHER STATE" - Driving octave-leaping acid variation */
    {
        static const uint8_t N[16] = {36, 48, 36, 51, 36, 48, 43, 39, 36, 48, 55, 48, 46, 43, 39, 46};
        static const uint8_t F[16] = { A,  S,  0, AS,  0,  S,  A,  0,  A,  0, AS,  S,  0,  A,  S,  A};
        load_pat(&bank->patterns[1], 16, 0, N, F);
    }
    /* Group I, 2A: "DA FUNK" - Dirty sliding D-minor funk acid (crushes with DS-1 ON!) */
    {
        static const uint8_t N[16] = {38, 38, 41, 45, 50, 48, 45, 38, 38, 38, 41, 43, 45, 48, 41, 36};
        static const uint8_t F[16] = { A,  T,  S,  0, AS,  S,  0,  R,  A,  0,  S,  A,  S,  0,  A,  S};
        load_pat(&bank->patterns[2], 16, 0, N, F);
    }
    /* Group I, 2B: "ENERGY FLASH" - Dark rolling techno pulse with offbeat accents */
    {
        static const uint8_t N[16] = {33, 33, 45, 33, 33, 36, 33, 40, 33, 33, 45, 33, 43, 40, 36, 33};
        static const uint8_t F[16] = { 0,  0,  A,  0,  0,  S,  0,  A,  0,  0, AS,  0,  A,  S,  0,  0};
        load_pat(&bank->patterns[3], 16, 0, N, F);
    }
    /* Group I, 3A: "ACPERIA" - Hardfloor-style double-accent C13 buildup monster */
    {
        static const uint8_t N[16] = {36, 48, 39, 43, 36, 48, 51, 48, 36, 36, 43, 46, 48, 43, 39, 36};
        static const uint8_t F[16] = { A,  A,  S,  0,  A, AS,  A,  S,  0,  A,  A,  S,  A,  0,  S,  0};
        load_pat(&bank->patterns[4], 16, 0, N, F);
    }
    /* Group I, 3B: "SQUARE ELECTRO" - Syncopated hollow bass groove */
    {
        static const uint8_t N[16] = {36, 36, 48, 36, 46, 36, 43, 41, 36, 36, 51, 48, 43, 36, 34, 36};
        static const uint8_t F[16] = { A,  R,  A,  0,  S,  R,  A,  S,  0,  R, AS,  0,  A,  R,  S,  0};
        load_pat(&bank->patterns[5], 16, 0, N, F);
    }
    /* Group I, 4A: "PHRYGIAN RAVE" - Dark E-Phrygian warehouse acid */
    {
        static const uint8_t N[16] = {40, 40, 41, 40, 52, 40, 47, 41, 40, 43, 41, 40, 52, 53, 47, 41};
        static const uint8_t F[16] = { A,  0,  S,  0, AS,  0,  A,  S,  0,  A,  S,  0,  A, AS,  S,  A};
        load_pat(&bank->patterns[6], 16, 0, N, F);
    }
    /* Group I, 4B: "TRIPLET ACID" - Classic 12-step Triplet (3/4) rolling rave pattern */
    {
        static const uint8_t N[16] = {36, 48, 39, 36, 43, 46, 36, 51, 48, 43, 39, 34, 36, 36, 36, 36};
        static const uint8_t F[16] = { A,  S,  0,  0,  A,  S,  A, AS,  0,  0,  S,  A,  R,  R,  R,  R};
        load_pat(&bank->patterns[7], 12, 1, N, F);
    }

    /* Populate remaining Group I patterns (5A..8B) with musical randomized acid patterns */
    {
        td3_seq_t tmp;
        tmp.rng = 0xAC1D0303u;
        for (i = 8; i < 16; i++)
            td3_seq_randomize(&tmp, bank, (uint8_t)i, (uint8_t)(i % TD3_NUM_SCALES));
    }

    /* Default Tracks 1..7: ready-to-play multi-bar acid arrangements! */
    bank->tracks[0].length = 4;
    bank->tracks[0].pats[0] = 0; bank->tracks[0].pats[1] = 0;
    bank->tracks[0].pats[2] = 1; bank->tracks[0].pats[3] = 4;

    bank->tracks[1].length = 4;
    bank->tracks[1].pats[0] = 2; bank->tracks[1].pats[1] = 2;
    bank->tracks[1].pats[2] = 3; bank->tracks[1].pats[3] = 6;

    for (i = 2; i < TD3_NUM_TRACKS; i++) {
        bank->tracks[i].length = 2;
        bank->tracks[i].pats[0] = (uint8_t)((i * 2u) % 16u);
        bank->tracks[i].pats[1] = (uint8_t)((i * 2u + 1u) % 16u);
    }
}

void td3_seq_init(td3_seq_t *seq)
{
    uint32_t i;
    uint8_t *p = (uint8_t *)seq;
    for (i = 0; i < sizeof(*seq); i++)
        p[i] = 0;
    seq->queued_pat = 0xFFu;
    seq->midi_out_note = -1;
    seq->step_samples = 5011.0f;
    seq->rng = 0x303AC1D9u;
}

static float compute_step_samples(const td3_settings_t *cfg, const td3_pattern_t *pat, uint8_t step)
{
    float bpm = (float)cfg->bpm_x10 * 0.1f;
    if (bpm < 40.0f) bpm = 40.0f;
    if (bpm > 240.0f) bpm = 240.0f;
    /* 44100 * 60 / bpm = samples per quarter note */
    float quarter = 2646000.0f / bpm;
    float base = pat->triplet ? (quarter * (1.0f / 3.0f)) : (quarter * 0.25f);
    if (pat->swing > 0u && !pat->triplet) {
        float sw = (float)pat->swing * 0.006f; /* 0..0.30 max swing ratio */
        base *= (step & 1u) ? (1.0f - sw) : (1.0f + sw);
    }
    return base;
}

static void send_midi_note_off(td3_seq_t *seq, const td3_settings_t *cfg, td3_midi_tx_fn tx)
{
    if (seq->midi_out_note >= 0) {
        if (tx && cfg->midi_out)
            tx(midi_pkt3(0x08u, (uint8_t)(0x80u | (cfg->midi_ch & 15u)), (uint8_t)seq->midi_out_note, 0u));
        seq->midi_out_note = -1;
    }
}

static void trigger_step(td3_seq_t *seq, td3_dsp_t *dsp, const td3_settings_t *cfg,
                         const td3_bank_t *bank, td3_midi_tx_fn tx)
{
    const td3_pattern_t *pat = &bank->patterns[seq->cur_pat % TD3_NUM_PATTERNS];
    uint8_t st_idx = seq->cur_step % (pat->length ? pat->length : 1u);
    const td3_step_t *st = &pat->steps[st_idx];
    uint8_t flags = st->flags;

    /* Update beat LED (lights on every quarter note: steps 0,4,8,12 or 0,3,6,9 in triplet) */
    uint8_t div = pat->triplet ? 3u : 4u;
    if ((st_idx % div) == 0u) {
        seq->beat_led = 6u;              /* ~96 ms flash */
        seq->bar_led = (st_idx == 0u) ? 1u : 0u;
    }

    /* Calculate exact length of this step */
    float slen = seq->ext_clock_active ? seq->ext_step_est : compute_step_samples(cfg, pat, st_idx);
    if (slen < 800.0f) slen = 800.0f;
    seq->step_samples = slen;
    seq->gate_sent_off = 0u;

    /* Check if next step is TIE -> extend gate across whole step */
    uint8_t next_idx = (uint8_t)((st_idx + 1u) % (pat->length ? pat->length : 1u));
    uint8_t next_is_tie = (pat->steps[next_idx].flags & TD3_SF_TIE) ? 1u : 0u;
    uint8_t is_slide = (flags & TD3_SF_SLIDE) ? 1u : 0u;

    if (flags & TD3_SF_REST) {
        td3_dsp_note_off(dsp);
        send_midi_note_off(seq, cfg, tx);
        seq->prev_step_slide = 0u;
        seq->gate_sent_off = 1u;
        seq->gate_samples = 0u;
        return;
    }

    if (flags & TD3_SF_TIE) {
        /* TIE continues current note without retriggering MEG/VCA! */
        if (is_slide || next_is_tie) {
            seq->gate_samples = (uint32_t)slen + 100u; /* Hold through boundary */
        } else {
            seq->gate_samples = (uint32_t)(slen * 0.56f);
        }
        seq->prev_step_slide = is_slide;
        return;
    }

    /* Normal or Accented step */
    int32_t note = (int32_t)st->note + (int32_t)cfg->transpose;
    if (note < 12) note = 12;
    if (note > 96) note = 96;
    uint8_t accent = (flags & TD3_SF_ACCENT) ? 1u : 0u;
    uint8_t slide_in = seq->prev_step_slide;

    /* Trigger DSP! */
    td3_dsp_note_on(dsp, note, accent, slide_in);

    /* Authentic MIDI Out with legato overlap for slides & high velocity for accent! */
    if (tx && cfg->midi_out) {
        uint8_t ch = (uint8_t)(cfg->midi_ch & 15u);
        uint8_t vel = accent ? 124u : 84u;
        int32_t prev_note = seq->midi_out_note;
        if (!slide_in && prev_note >= 0) {
            tx(midi_pkt3(0x08u, (uint8_t)(0x80u | ch), (uint8_t)prev_note, 0u));
            prev_note = -1;
        }
        tx(midi_pkt3(0x09u, (uint8_t)(0x90u | ch), (uint8_t)note, vel));
        if (slide_in && prev_note >= 0 && prev_note != note)
            tx(midi_pkt3(0x08u, (uint8_t)(0x80u | ch), (uint8_t)prev_note, 0u));
        seq->midi_out_note = note;
    }

    /* Authentic TB-303 gate duty cycle (~55% normal, 100% legato if Slide or next Tie!) */
    if (is_slide || next_is_tie)
        seq->gate_samples = (uint32_t)slen + 100u;
    else
        seq->gate_samples = (uint32_t)(slen * 0.54f);

    seq->prev_step_slide = is_slide;
}

static void advance_step(td3_seq_t *seq, td3_dsp_t *dsp, const td3_settings_t *cfg,
                         const td3_bank_t *bank, td3_midi_tx_fn tx)
{
    const td3_pattern_t *pat = &bank->patterns[seq->cur_pat % TD3_NUM_PATTERNS];
    uint8_t len = pat->length ? pat->length : 16u;
    seq->cur_step++;
    if (seq->cur_step >= len) {
        seq->cur_step = 0u;
        /* Handle bar-boundary transitions cleanly */
        if (seq->mode == TD3_MODE_TRACK_PLAY) {
            const td3_track_t *tr = &bank->tracks[cfg->track % TD3_NUM_TRACKS];
            uint8_t tlen = tr->length ? tr->length : 1u;
            seq->track_pos = (uint8_t)((seq->track_pos + 1u) % tlen);
            seq->cur_pat = tr->pats[seq->track_pos] % TD3_NUM_PATTERNS;
        } else if (seq->queued_pat != 0xFFu) {
            seq->cur_pat = seq->queued_pat % TD3_NUM_PATTERNS;
            seq->queued_pat = 0xFFu;
        } else if (seq->chain_ab) {
            seq->cur_pat ^= 1u;          /* Seamlessly alternate Section A <-> Section B! */
        }
    }
    trigger_step(seq, dsp, cfg, bank, tx);
}

void td3_seq_start(td3_seq_t *seq, td3_dsp_t *dsp, const td3_settings_t *cfg,
                   const td3_bank_t *bank, td3_midi_tx_fn tx)
{
    seq->playing = 1u;
    seq->cur_step = 0u;
    seq->sample_accum = 0.0f;
    seq->clock_accum = 0.0f;
    seq->prev_step_slide = 0u;
    seq->ext_tick_count = 0u;

    if (seq->mode == TD3_MODE_TRACK_PLAY) {
        const td3_track_t *tr = &bank->tracks[cfg->track % TD3_NUM_TRACKS];
        seq->track_pos = 0u;
        seq->cur_pat = tr->pats[0] % TD3_NUM_PATTERNS;
    } else {
        seq->cur_pat = cfg->pattern % TD3_NUM_PATTERNS;
    }
    seq->queued_pat = 0xFFu;

    if (tx && cfg->midi_out && !seq->ext_clock_active)
        tx(midi_rt(0xFAu));              /* MIDI Start */

    trigger_step(seq, dsp, cfg, bank, tx);
}

void td3_seq_stop(td3_seq_t *seq, td3_dsp_t *dsp, const td3_settings_t *cfg, td3_midi_tx_fn tx)
{
    seq->playing = 0u;
    seq->prev_step_slide = 0u;
    seq->beat_led = 0u;
    seq->bar_led = 0u;
    td3_dsp_note_off(dsp);
    send_midi_note_off(seq, cfg, tx);
    if (tx && cfg->midi_out && !seq->ext_clock_active)
        tx(midi_rt(0xFCu));              /* MIDI Stop */
}

void td3_seq_process_audio(td3_seq_t *seq, td3_dsp_t *dsp, const td3_settings_t *cfg,
                           const td3_bank_t *bank, td3_meter_t *meter,
                           int32_t *lr, uint32_t n, float master_gain, td3_midi_tx_fn tx)
{
    /* Timeout external clock after ~1.5s without 0xF8 ticks */
    if (seq->ext_clock_active) {
        seq->ext_samples_since_tick += n;
        if (seq->ext_samples_since_tick > 66150u)
            seq->ext_clock_active = 0u;
    }

    if (!seq->playing) {
        td3_dsp_render(dsp, cfg, meter, lr, n, master_gain);
        return;
    }

    /* Emit internal 24 PPQN MIDI clock ticks accurately when master */
    if (tx && cfg->midi_out && !seq->ext_clock_active) {
        float bpm = (float)cfg->bpm_x10 * 0.1f;
        if (bpm < 40.0f) bpm = 40.0f;
        float tick_samps = 110250.0f / bpm; /* 44100 * 60 / (bpm * 24) */
        seq->clock_accum += (float)n;
        while (seq->clock_accum >= tick_samps) {
            seq->clock_accum -= tick_samps;
            tx(midi_rt(0xF8u));
        }
    }

    /* Sample-accurate sub-block splitting at exact gate-off and step boundaries! */
    uint32_t done = 0u;
    while (done < n) {
        uint32_t rem = n - done;
        uint32_t chunk = rem;

        /* Check gate-off event inside this block */
        if (!seq->gate_sent_off && seq->gate_samples > 0u) {
            float until_off = (float)seq->gate_samples - seq->sample_accum;
            if (until_off <= 0.0f) {
                td3_dsp_note_off(dsp);
                send_midi_note_off(seq, cfg, tx);
                seq->gate_sent_off = 1u;
            } else if (until_off < (float)chunk) {
                chunk = (uint32_t)until_off;
                if (chunk == 0u) chunk = 1u;
            }
        }

        /* Check next step boundary (only when running on internal clock) */
        if (!seq->ext_clock_active) {
            float until_step = seq->step_samples - seq->sample_accum;
            if (until_step <= 0.0f) {
                seq->sample_accum -= seq->step_samples;
                if (seq->sample_accum < 0.0f) seq->sample_accum = 0.0f;
                advance_step(seq, dsp, cfg, bank, tx);
                continue;
            } else if (until_step < (float)chunk) {
                chunk = (uint32_t)until_step;
                if (chunk == 0u) chunk = 1u;
            }
        }

        td3_dsp_render(dsp, cfg, meter, lr + done * 2u, chunk, master_gain);
        seq->sample_accum += (float)chunk;
        done += chunk;

        /* Trigger exact boundary events if we landed right on them */
        if (!seq->gate_sent_off && seq->gate_samples > 0u && seq->sample_accum >= (float)seq->gate_samples) {
            td3_dsp_note_off(dsp);
            send_midi_note_off(seq, cfg, tx);
            seq->gate_sent_off = 1u;
        }
        if (!seq->ext_clock_active && seq->sample_accum >= seq->step_samples) {
            seq->sample_accum -= seq->step_samples;
            if (seq->sample_accum < 0.0f) seq->sample_accum = 0.0f;
            advance_step(seq, dsp, cfg, bank, tx);
        }
    }
}

void td3_seq_midi_in(td3_seq_t *seq, td3_dsp_t *dsp, td3_settings_t *cfg,
                     const td3_bank_t *bank, uint32_t pkt, int port, td3_midi_tx_fn tx)
{
    uint8_t st = (uint8_t)((pkt >> 8) & 0xFFu);
    uint8_t d1 = (uint8_t)((pkt >> 16) & 0x7Fu);
    uint8_t d2 = (uint8_t)((pkt >> 24) & 0x7Fu);

    /* Real-time clock & transport sync (filtered by sync_mode) */
    if (st >= 0xF8u) {
        int accept = (cfg->sync_mode == TD3_SYNC_AUTO)
                  || (cfg->sync_mode == TD3_SYNC_USB  && port == 0)
                  || (cfg->sync_mode == TD3_SYNC_BLE  && port == 1)
                  || (cfg->sync_mode == TD3_SYNC_MIDI && port == 2);
        if (!accept)
            return;
        if (st == 0xFAu) { /* Start */
            seq->ext_clock_active = 1u;
            seq->ext_samples_since_tick = 0u;
            td3_seq_start(seq, dsp, cfg, bank, tx);
        } else if (st == 0xFCu) { /* Stop */
            td3_seq_stop(seq, dsp, cfg, tx);
        } else if (st == 0xF8u) { /* 24 PPQN Clock */
            uint32_t dt = seq->ext_samples_since_tick;
            seq->ext_samples_since_tick = 0u;
            seq->ext_clock_active = 1u;
            const td3_pattern_t *pat = &bank->patterns[seq->cur_pat % TD3_NUM_PATTERNS];
            uint32_t tps = pat->triplet ? 8u : 6u; /* 24 PPQN: 6 ticks per 16th, 8 per triplet */
            if (dt > 200u && dt < 15000u)
                seq->ext_step_est = seq->ext_step_est * 0.7f + (float)(dt * tps) * 0.3f;
            if (seq->playing) {
                seq->ext_tick_count++;
                if (seq->ext_tick_count >= tps) {
                    seq->ext_tick_count = 0u;
                    seq->sample_accum = 0.0f;
                    advance_step(seq, dsp, cfg, bank, tx);
                }
            }
        }
        return;
    }

    /* Channel messages: filter to configured MIDI channel */
    uint8_t msg = st & 0xF0u;
    uint8_t ch  = st & 0x0Fu;
    if (ch != (cfg->midi_ch & 0x0Fu))
        return;

    if (msg == 0x90u && d2 > 0u) {
        /* External MIDI Note On (legato slide when overlapping, accent on high velocity!) */
        uint8_t slide = seq->live_count > 0u ? 1u : 0u;
        uint8_t accent = (d2 >= cfg->accent_vel_thresh) ? 1u : 0u;
        if (seq->live_count < 8u)
            seq->live_stack[seq->live_count++] = (int8_t)d1;
        td3_dsp_note_on(dsp, (int32_t)d1, accent, slide);
    } else if (msg == 0x80u || (msg == 0x90u && d2 == 0u)) {
        uint32_t i, j;
        for (i = 0; i < seq->live_count; i++) {
            if (seq->live_stack[i] == (int8_t)d1) {
                for (j = i; j + 1u < seq->live_count; j++)
                    seq->live_stack[j] = seq->live_stack[j + 1u];
                seq->live_count--;
                break;
            }
        }
        if (seq->live_count > 0u)
            td3_dsp_note_on(dsp, (int32_t)seq->live_stack[seq->live_count - 1u], 0u, 1u);
        else if (!seq->playing)
            td3_dsp_note_off(dsp);
    } else if (msg == 0xB0u) {
        /* Standard Synth CC Automation for all TD-3-AM knobs! */
        uint16_t val = (uint16_t)((uint32_t)d2 * 1000u / 127u);
        switch (d1) {
        case 74u: cfg->cutoff     = val; break;              /* CC74: VCF Cutoff */
        case 71u: cfg->resonance  = val; break;              /* CC71: VCF Resonance */
        case 75u: cfg->env_mod    = val; break;              /* CC75: Env Mod */
        case 72u: cfg->decay      = val; break;              /* CC72: Decay */
        case 76u: cfg->accent     = val; break;              /* CC76: Accent */
        case 77u: cfg->dist_drive = val; break;              /* CC77: Distortion Drive */
        case 78u: cfg->dist_tone  = val; break;              /* CC78: Distortion Tone */
        case 79u: cfg->dist_level = val; break;              /* CC79: Distortion Level */
        case 80u: cfg->dist_on    = d2 >= 64u ? 1u : 0u; break; /* CC80: Distortion Switch */
        case 81u: cfg->waveform   = d2 >= 64u ? 1u : 0u; break; /* CC81: Waveform Saw/Sqr */
        default: break;
        }
    }
}

void td3_seq_live_key_on(td3_seq_t *seq, td3_dsp_t *dsp, const td3_settings_t *cfg,
                         td3_bank_t *bank, int32_t midi_note, uint8_t vel, td3_midi_tx_fn tx)
{
    uint8_t accent = (vel >= cfg->accent_vel_thresh) ? 1u : 0u;
    uint8_t slide = (seq->live_count > 0u) ? 1u : 0u;

    /* Clamp bass range cleanly */
    if (midi_note < 12) midi_note = 12;
    if (midi_note > 96) midi_note = 96;

    /* Track held keys for monophonic legato slide */
    if (seq->live_count < 8u)
        seq->live_stack[seq->live_count++] = (int8_t)midi_note;

    /* Audition immediately on the TD-3 voice! */
    td3_dsp_note_on(dsp, midi_note, accent, slide);

    /* Send MIDI Out when playing live */
    if (tx && cfg->midi_out && !seq->playing) {
        uint8_t ch = (uint8_t)(cfg->midi_ch & 15u);
        tx(midi_pkt3(0x09u, (uint8_t)(0x90u | ch), (uint8_t)midi_note, vel ? vel : 100u));
    }

    /* Record directly into pattern if in Pitch Write, Grid Edit, or Live REC! */
    td3_pattern_t *pat = &bank->patterns[seq->cur_pat % TD3_NUM_PATTERNS];
    uint8_t len = pat->length ? pat->length : 16u;
    if (seq->mode == TD3_MODE_PITCH_WR) {
        td3_step_t *st = &pat->steps[seq->edit_step % len];
        st->note = (uint8_t)midi_note;
        st->flags &= (uint8_t)~(TD3_SF_REST | TD3_SF_TIE);
        if (accent) st->flags |= TD3_SF_ACCENT;
        seq->edit_step = (uint8_t)((seq->edit_step + 1u) % len);
        seq->dirty = 1u;
    } else if (seq->mode == TD3_MODE_PAT_GRID) {
        td3_step_t *st = &pat->steps[seq->edit_step % len];
        st->note = (uint8_t)midi_note;
        st->flags &= (uint8_t)~(TD3_SF_REST | TD3_SF_TIE);
        seq->dirty = 1u;
    } else if (seq->playing && seq->live_rec_armed) {
        td3_step_t *st = &pat->steps[seq->cur_step % len];
        st->note = (uint8_t)midi_note;
        st->flags = (uint8_t)((accent ? TD3_SF_ACCENT : 0u) | (slide ? TD3_SF_SLIDE : 0u));
        seq->dirty = 1u;
    }
}

void td3_seq_live_key_off(td3_seq_t *seq, td3_dsp_t *dsp, const td3_settings_t *cfg,
                          int32_t midi_note, td3_midi_tx_fn tx)
{
    uint32_t i, j;
    for (i = 0; i < seq->live_count; i++) {
        if (seq->live_stack[i] == (int8_t)midi_note) {
            for (j = i; j + 1u < seq->live_count; j++)
                seq->live_stack[j] = seq->live_stack[j + 1u];
            seq->live_count--;
            break;
        }
    }
    if (tx && cfg->midi_out && !seq->playing) {
        uint8_t ch = (uint8_t)(cfg->midi_ch & 15u);
        tx(midi_pkt3(0x08u, (uint8_t)(0x80u | ch), (uint8_t)midi_note, 0u));
    }
    if (seq->live_count > 0u) {
        /* Classic mono legato return to previous held key! */
        td3_dsp_note_on(dsp, (int32_t)seq->live_stack[seq->live_count - 1u], 0u, 1u);
    } else if (!seq->playing) {
        td3_dsp_note_off(dsp);
    }
}

void td3_seq_select_pattern(td3_seq_t *seq, td3_settings_t *cfg, uint8_t pat_idx)
{
    pat_idx %= TD3_NUM_PATTERNS;
    cfg->pattern = pat_idx;
    if (seq->playing) {
        seq->queued_pat = pat_idx;
    } else {
        seq->cur_pat = pat_idx;
        seq->queued_pat = 0xFFu;
    }
}

/* Musical Acid 303 Pattern Generator (TD-3 RAND!) */
void td3_seq_randomize(td3_seq_t *seq, td3_bank_t *bank, uint8_t pat_idx, uint8_t scale)
{
    static const uint8_t SCALES[TD3_NUM_SCALES][8] = {
        {0, 0, 3, 5, 6, 7, 10, 12},      /* ACID MIN (C, Eb, F, Gb, G, Bb, C) */
        {0, 2, 3, 5, 7, 8, 10, 12},      /* MINOR */
        {0, 1, 3, 5, 7, 8, 10, 12},      /* PHRYGIAN (dark warehouse acid) */
        {0, 2, 3, 5, 7, 9, 10, 12},      /* DORIAN (funky acid) */
        {0, 0, 3, 5, 7, 10, 12, 15},     /* PENTATONIC */
        {0, 2, 4, 5, 7, 9, 11, 12},      /* MAJOR */
    };
    td3_pattern_t *pat = &bank->patterns[pat_idx % TD3_NUM_PATTERNS];
    uint8_t len = pat->length ? pat->length : 16u;
    const uint8_t *sc = SCALES[scale % TD3_NUM_SCALES];
    uint32_t i;

    for (i = 0; i < TD3_MAX_STEPS; i++) {
        uint32_t r = rng_next(seq);
        uint8_t flags = 0u;
        uint8_t note = 36u;              /* Root C2 */

        if (i >= len) {
            pat->steps[i].note = 36u;
            pat->steps[i].flags = TD3_SF_REST;
            continue;
        }
        /* Beat 1 is always anchored on root (with accent 75% of the time!) */
        if (i == 0u) {
            note = 36u;
            flags = ((r & 3u) != 0u) ? TD3_SF_ACCENT : 0u;
        } else {
            uint32_t kind = r % 100u;
            if (kind < 16u) {
                flags = TD3_SF_REST;
            } else if (kind < 24u) {
                flags = TD3_SF_TIE;
                note = pat->steps[i - 1u].note;
            } else {
                /* 45% root anchor, 55% scale degree; occasional +1 oct jump */
                uint8_t deg = ((r >> 8) % 100u < 42u) ? 0u : sc[(r >> 12) & 7u];
                int32_t oct = 0;
                uint32_t oroll = (r >> 16) % 100u;
                if (oroll < 24u) oct = 12;
                else if (oroll < 32u) oct = -12;
                note = (uint8_t)(36 + (int32_t)deg + oct);
                if (note < 24u) note = 24u;
                if (note > 64u) note = 64u;
                /* Accent (~32%) and Slide (~28%) */
                if (((r >> 20) % 100u) < 32u) flags |= TD3_SF_ACCENT;
                if (((r >> 24) % 100u) < 28u) flags |= TD3_SF_SLIDE;
            }
        }
        pat->steps[i].note = note;
        pat->steps[i].flags = flags;
    }
    seq->dirty = 1u;
}

void td3_seq_clear_pattern(td3_bank_t *bank, uint8_t pat_idx)
{
    td3_pattern_t *pat = &bank->patterns[pat_idx % TD3_NUM_PATTERNS];
    uint32_t i;
    for (i = 0; i < TD3_MAX_STEPS; i++) {
        pat->steps[i].note = 36u;
        pat->steps[i].flags = TD3_SF_REST;
    }
}

void td3_seq_copy_pattern(td3_seq_t *seq, const td3_bank_t *bank, uint8_t pat_idx)
{
    seq->clipboard = bank->patterns[pat_idx % TD3_NUM_PATTERNS];
    seq->has_clipboard = 1u;
}

void td3_seq_paste_pattern(td3_seq_t *seq, td3_bank_t *bank, uint8_t pat_idx)
{
    if (!seq->has_clipboard)
        return;
    bank->patterns[pat_idx % TD3_NUM_PATTERNS] = seq->clipboard;
    seq->dirty = 1u;
}

void td3_seq_transpose_pattern(td3_bank_t *bank, uint8_t pat_idx, int32_t semitones)
{
    td3_pattern_t *pat = &bank->patterns[pat_idx % TD3_NUM_PATTERNS];
    uint32_t i;
    for (i = 0; i < TD3_MAX_STEPS; i++) {
        int32_t n = (int32_t)pat->steps[i].note + semitones;
        if (n < 24) n = 24;
        if (n > 72) n = 72;
        pat->steps[i].note = (uint8_t)n;
    }
}

void td3_pat_label(uint8_t pat_idx, char *out)
{
    static const char *const GRP[4] = {"I", "II", "III", "IV"};
    uint8_t g = (pat_idx >> 4) & 3u;
    uint8_t p = ((pat_idx >> 1) & 7u) + 1u;
    char sec = (pat_idx & 1u) ? 'B' : 'A';
    const char *gs = GRP[g];
    while (*gs)
        *out++ = *gs++;
    *out++ = '-';
    *out++ = (char)('0' + p);
    *out++ = sec;
    *out = 0;
}

const char *td3_scale_name(uint8_t scale)
{
    static const char *const S[TD3_NUM_SCALES] = {
        "ACID MIN", "MINOR", "PHRYGIAN", "DORIAN", "PENTA", "MAJOR"
    };
    return S[scale % TD3_NUM_SCALES];
}

const char *td3_sync_name(uint8_t sync)
{
    static const char *const N[5] = {"INT", "MIDI", "USB", "BLE", "AUTO"};
    return N[sync < 5u ? sync : 0u];
}

const char *td3_mode_name(uint8_t mode)
{
    static const char *const M[5] = {"PAT PLAY", "STEP GRID", "PITCH WR", "TIME WR", "TRK PLAY"};
    return M[mode < 5u ? mode : 0u];
}
