/* SPDX-License-Identifier: MPL-2.0
 * TD-3-AM Custom Firmware for M-VAVE FM-1
 * Core application integration: audio ISR, hardware controls, LED choreography, MIDI & flash store.
 * Compiled as part of fm1-base unity build (after gfx.c and announce.c). */
#include "fastmath.h"
#include "td3_state.h"
#include "dsp/td3_dsp.h"
#include "seq/td3_seq.c"
#include "ui/td3_ui.c"

/* Static firmware state (bank placed in .pool so .bss stays tiny & roomy!) */
static td3_settings_t g_cfg;
static td3_bank_t     g_bank PLAT_POOL;
static td3_dsp_t      g_dsp;
static td3_seq_t      g_seq;
static td3_meter_t    g_meter;
static td3_ui_t       g_ui;

/* Input edge tracking */
static uint32_t g_prev_keys;
static uint32_t g_prev_btn;
static uint8_t  g_key_note[NKEYS];       /* Exact MIDI note triggered per key (for clean release across octaves) */
static uint8_t  g_key_active[NKEYS];
static uint32_t g_save_flash_until;

/* ----------------------------------------------------------- MIDI Output --- */
static void td3_midi_tx(uint32_t pkt)
{
    plat_midi_send(pkt, TO_USB | TO_BLE);
}

/* --------------------------------------------------------- Audio Interrupt --- */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    /* Drain incoming USB, TRS & Bluetooth MIDI packets right inside the audio ISR */
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint8_t st = (uint8_t)((pkt >> 8) & 0xFFu);
        td3_seq_midi_in(&g_seq, &g_dsp, &g_cfg, &g_bank, pkt, port, td3_midi_tx);
        if ((st & 0xF0u) == 0xB0u)
            g_ui.dirty_mask = 3u;        /* Redraw knobs on MIDI CC automation */
    }

    float master = (float)master_q12 * (1.0f / 4096.0f);
    td3_seq_process_audio(&g_seq, &g_dsp, &g_cfg, &g_bank, &g_meter, lr, n, master, td3_midi_tx);
}

void app_panic(void)
{
    td3_seq_stop(&g_seq, &g_dsp, &g_cfg, td3_midi_tx);
    td3_dsp_reset(&g_dsp);
}

/* ----------------------------------------------------------- Persistence --- */
static void load_all(void)
{
    if (plat_store_load(OBJ_SETTINGS, &g_cfg, sizeof g_cfg) != (int)sizeof g_cfg
        || g_cfg.magic != TD3_MAGIC_PATCH
        || g_cfg.bpm_x10 < 400u || g_cfg.bpm_x10 > 2400u
        || g_cfg.pattern >= TD3_NUM_PATTERNS
        || g_cfg.waveform > 1u || g_cfg.dist_on > 1u) {
        td3_settings_defaults(&g_cfg);
    }
    if (plat_store_load(OBJ_BANK, &g_bank, sizeof g_bank) != (int)sizeof g_bank
        || g_bank.magic != TD3_MAGIC_BANK) {
        td3_bank_factory_init(&g_bank);
    }
    g_seq.cur_pat = g_cfg.pattern % TD3_NUM_PATTERNS;
    g_seq.dirty = 0u;
}

static void save_all(void)
{
    int r1 = plat_store_save(OBJ_SETTINGS, &g_cfg, sizeof g_cfg);
    int r2 = plat_store_save(OBJ_BANK, &g_bank, sizeof g_bank);
    if (r1 == 0 && r2 == 0) {
        g_seq.dirty = 0u;
        g_save_flash_until = plat_ms() + 600u;
        app_say("SAVED", "FLASH OK");
    } else {
        app_say("SAVE", "FAILED");
    }
}

int td3_ble_off(void) { return g_cfg.ble_off != 0u; }

void app_init(void)
{
    td3_dsp_init(&g_dsp);
    td3_seq_init(&g_seq);
    td3_ui_init(&g_ui);
    load_all();
}

void app_splash(void)
{
    td3_ui_draw_splash();
}

void app_say(const char *a, const char *b)
{
    char t[56];
    td3_ui_toast(&g_ui, a, b, plat_ms());
    if (ann_on()) {
        t[0] = 0;
        td_cat(t, a ? a : "");
        if (b && b[0]) {
            td_cat(t, " ");
            td_cat(t, b);
        }
        ann_say(t, 0, ANN_NOW);
    }
}

/* ----------------------------------------------------- Parameter Helpers --- */
static uint16_t step_u16(uint16_t v, int32_t delta, uint16_t lo, uint16_t hi)
{
    int32_t nv = (int32_t)v + delta;
    if (nv < (int32_t)lo) nv = (int32_t)lo;
    if (nv > (int32_t)hi) nv = (int32_t)hi;
    return (uint16_t)nv;
}

static void touch_knob(uint8_t idx, const char *name, int32_t pct_or_val, const char *suffix)
{
    char buf[16], num[12];
    g_ui.active_knob = idx;
    g_ui.active_knob_until = plat_ms() + 900u;
    g_ui.dirty_mask = 3u;
    g_seq.dirty = 1u;
    buf[0] = 0;
    td_int(pct_or_val, num);
    td_cat(buf, num);
    if (suffix) td_cat(buf, suffix);
    app_say(name, buf);
}

static void adjust_global_item(int32_t d)
{
    char buf[20], num[12];
    td3_pattern_t *pat = &g_bank.patterns[g_seq.cur_pat % TD3_NUM_PATTERNS];
    if (d == 0) return;

    switch (g_ui.glo_cursor) {
    case 0: /* PLAY MODE: PAT PLAY <-> TRACK PLAY */
        g_seq.mode = (g_seq.mode == TD3_MODE_TRACK_PLAY) ? TD3_MODE_PAT_PLAY : TD3_MODE_TRACK_PLAY;
        app_say("MODE", td3_mode_name(g_seq.mode));
        break;
    case 1: { /* PATTERN GROUP I..IV */
        int32_t grp = ((int32_t)(g_seq.cur_pat >> 4) + (d > 0 ? 1 : -1)) & 3;
        uint8_t np = (uint8_t)((grp << 4) | (g_seq.cur_pat & 0x0Fu));
        td3_seq_select_pattern(&g_seq, &g_cfg, np);
        td3_pat_label(np, buf);
        app_say("GROUP", buf);
        break;
    }
    case 2: { /* TRACK 1..7 */
        int32_t t = clamp((int32_t)g_cfg.track + (d > 0 ? 1 : -1), 0, (int32_t)TD3_NUM_TRACKS - 1);
        g_cfg.track = (uint8_t)t;
        td_int(t + 1, num);
        app_say("TRACK", num);
        break;
    }
    case 3: { /* PAT LENGTH 1..16 */
        int32_t nl = clamp((int32_t)pat->length + (d > 0 ? 1 : -1), 1, 16);
        pat->length = (uint8_t)nl;
        td_int(nl, num);
        app_say("LENGTH", num);
        break;
    }
    case 4: /* TRIPLET 3/4 */
        pat->triplet ^= 1u;
        pat->length = pat->triplet ? 12u : 16u;
        app_say("TRIPLET", pat->triplet ? "ON 12" : "OFF 16");
        break;
    case 5: { /* SWING 0..50% */
        int32_t sw = clamp((int32_t)pat->swing + d * 2, 0, 50);
        pat->swing = (uint8_t)sw;
        td_int(sw, buf); td_cat(buf, "%");
        app_say("SWING", buf);
        break;
    }
    case 6: { /* CLOCK SYNC */
        int32_t s = clamp((int32_t)g_cfg.sync_mode + (d > 0 ? 1 : -1), 0, 4);
        g_cfg.sync_mode = (uint8_t)s;
        app_say("SYNC", td3_sync_name(g_cfg.sync_mode));
        break;
    }
    case 7: { /* MIDI CHANNEL 1..16 */
        int32_t ch = clamp((int32_t)g_cfg.midi_ch + (d > 0 ? 1 : -1), 0, 15);
        g_cfg.midi_ch = (uint8_t)ch;
        td_int(ch + 1, num);
        app_say("MIDI CH", num);
        break;
    }
    case 8: /* MIDI OUT ON/OFF */
        g_cfg.midi_out ^= 1u;
        app_say("MIDI OUT", g_cfg.midi_out ? "ON" : "OFF");
        break;
    case 9: { /* RAND SCALE */
        int32_t sc = ((int32_t)g_cfg.rand_scale + (d > 0 ? 1 : -1) + (int32_t)TD3_NUM_SCALES) % (int32_t)TD3_NUM_SCALES;
        g_cfg.rand_scale = (uint8_t)sc;
        app_say("SCALE", td3_scale_name(g_cfg.rand_scale));
        break;
    }
    case 10: /* BLUETOOTH MIDI ON/OFF */
        g_cfg.ble_off ^= 1u;
        plat_ble_enable(!g_cfg.ble_off);
        app_say("BLE MIDI", g_cfg.ble_off ? "OFF" : "ON");
        break;
    default: break;
    }
    g_seq.dirty = 1u;
    g_ui.dirty_mask = 3u;
}

/* -------------------------------------------------------- Hardware Input --- */
static void handle_input(void)
{
    uint32_t keys, btn = plat_buttons(), k;
    int32_t e;
    int shift = (btn >> B_SEL) & 1u;     /* SEL button acts as TD-3 FUNCTION / SHIFT modifier */
    td3_pattern_t *pat = &g_bank.patterns[g_seq.cur_pat % TD3_NUM_PATTERNS];
    uint8_t pat_len = pat->length ? pat->length : 16u;
    static const uint8_t WK[16] = PLAT_WHITE_KEYS;

    touch_poll();
    keys = touch_keys();

    /* ---- 1. 27-Key Silicone Piano Keyboard ---- */
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        int down = (keys & bit) && !(g_prev_keys & bit);
        int up   = !(keys & bit) && (g_prev_keys & bit);

        if (down) {
            /* SHIFT + White Keys 1..16: Instant Pattern Jump (1A..8B) on HOME, or Step Select on SEQ! */
            if (shift) {
                for (uint32_t wi = 0; wi < 16u; wi++) {
                    if (WK[wi] == (uint8_t)k) {
                        if (g_ui.view == TD3_VIEW_SEQ) {
                            g_seq.edit_step = (uint8_t)(wi % pat_len);
                            g_ui.dirty_mask = 3u;
                        } else {
                            uint8_t np = (uint8_t)((g_seq.cur_pat & 0x30u) | wi);
                            char pb[12];
                            td3_seq_select_pattern(&g_seq, &g_cfg, np);
                            td3_pat_label(np, pb);
                            app_say("PATTERN", pb);
                            g_ui.dirty_mask = 3u;
                        }
                        break;
                    }
                }
                continue;
            }

            /* Classic TD-3 TIME MODE: White Key 1 = NOTE, White Key 2 = TIE, White Key 3 = REST */
            if (g_ui.view == TD3_VIEW_SEQ && g_seq.mode == TD3_MODE_TIME_WR) {
                td3_step_t *st = &pat->steps[g_seq.edit_step % pat_len];
                if (k == WK[0]) {
                    st->flags &= (uint8_t)~(TD3_SF_REST | TD3_SF_TIE);
                    app_say("TIME", "NOTE");
                } else if (k == WK[1]) {
                    st->flags = (uint8_t)((st->flags & ~TD3_SF_REST) | TD3_SF_TIE);
                    app_say("TIME", "TIE");
                } else if (k == WK[2]) {
                    st->flags = (uint8_t)((st->flags & ~TD3_SF_TIE) | TD3_SF_REST);
                    app_say("TIME", "REST");
                }
                g_seq.edit_step = (uint8_t)((g_seq.edit_step + 1u) % pat_len);
                g_seq.dirty = 1u;
                g_ui.dirty_mask = 3u;
                continue;
            }

            /* Normal playing / Pitch Write / Grid Edit / Live Overdub! */
            int32_t note = 53 + (int32_t)k + 12 * (int32_t)g_cfg.kbd_octave;
            uint8_t vel = (uint8_t)touch_vel(k);
            if (vel == 0u) vel = 96u;
            g_key_note[k] = (uint8_t)clamp(note, 12, 96);
            g_key_active[k] = 1u;
            td3_seq_live_key_on(&g_seq, &g_dsp, &g_cfg, &g_bank, g_key_note[k], vel, td3_midi_tx);
            g_ui.dirty_mask = 3u;
        } else if (up && g_key_active[k]) {
            g_key_active[k] = 0u;
            td3_seq_live_key_off(&g_seq, &g_dsp, &g_cfg, g_key_note[k], td3_midi_tx);
            g_ui.dirty_mask = 3u;
        }
    }

    /* ---- 2. 14 Panel Function Buttons ---- */
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (g_prev_btn & bit))
            continue;

        if (k == B_HOME) {
            g_ui.view = TD3_VIEW_MAIN;
            if (g_seq.mode == TD3_MODE_PITCH_WR || g_seq.mode == TD3_MODE_TIME_WR || g_seq.mode == TD3_MODE_PAT_GRID)
                g_seq.mode = TD3_MODE_PAT_PLAY;
            g_ui.dirty_mask = 3u;
        } else if (k == B_FX) {
            if (g_ui.view == TD3_VIEW_DIST || shift) {
                /* Already on FX or SHIFT+FX: toggle Behringer TD-3 DS-1 Distortion ON/OFF! */
                g_cfg.dist_on ^= 1u;
                g_seq.dirty = 1u;
                app_say("DISTORTION", g_cfg.dist_on ? "ON" : "OFF");
            } else {
                g_ui.view = TD3_VIEW_DIST;
            }
            g_ui.dirty_mask = 3u;
        } else if (k == B_SEQ) {
            g_ui.view = TD3_VIEW_SEQ;
            if (g_seq.mode == TD3_MODE_PAT_PLAY || g_seq.mode == TD3_MODE_TRACK_PLAY)
                g_seq.mode = TD3_MODE_PAT_GRID;
            g_ui.dirty_mask = 3u;
        } else if (k == B_GLO) {
            g_ui.view = TD3_VIEW_GLO;
            g_ui.dirty_mask = 3u;
        } else if (k == B_PLAY) {
            if (g_seq.playing) {
                td3_seq_stop(&g_seq, &g_dsp, &g_cfg, td3_midi_tx);
                app_say("STOP", "");
            } else {
                td3_seq_start(&g_seq, &g_dsp, &g_cfg, &g_bank, td3_midi_tx);
                app_say("PLAY", "");
            }
            g_ui.dirty_mask = 3u;
        } else if (k == B_REC) {
            if (shift) {
                /* SHIFT + REC: CLEAR current pattern (like TD-3 CLEAR button!) */
                td3_seq_clear_pattern(&g_bank, g_seq.cur_pat);
                g_seq.dirty = 1u;
                app_say("PATTERN", "CLEARED");
            } else if (g_ui.view == TD3_VIEW_SEQ) {
                /* Toggle Classic TD-3 PITCH MODE Write! */
                g_seq.mode = (g_seq.mode == TD3_MODE_PITCH_WR) ? TD3_MODE_PAT_GRID : TD3_MODE_PITCH_WR;
                if (g_seq.mode == TD3_MODE_PITCH_WR) g_seq.edit_step = 0u;
                app_say("MODE", td3_mode_name(g_seq.mode));
            } else {
                /* Live overdub recording while playing! */
                g_seq.live_rec_armed ^= 1u;
                app_say("LIVE REC", g_seq.live_rec_armed ? "ARMED" : "OFF");
            }
            g_ui.dirty_mask = 3u;
        } else if (k == B_EDIT) {
            if (shift) {
                /* SHIFT + EDIT: PASTE copied pattern */
                td3_seq_paste_pattern(&g_seq, &g_bank, g_seq.cur_pat);
                app_say("PATTERN", g_seq.has_clipboard ? "PASTED" : "EMPTY");
            } else if (g_ui.view == TD3_VIEW_MAIN) {
                /* Flip authentic TD-3 WAVEFORM slide switch: SAW <-> SQUARE! */
                g_cfg.waveform ^= 1u;
                g_seq.dirty = 1u;
                app_say("WAVEFORM", g_cfg.waveform ? "SQUARE" : "SAWTOOTH");
            } else if (g_ui.view == TD3_VIEW_DIST) {
                /* Toggle Pre-VCF Overdrive Acid Mod */
                g_cfg.mod_overdrive ^= 1u;
                g_seq.dirty = 1u;
                app_say("VCF OD", g_cfg.mod_overdrive ? "ON" : "OFF");
            } else if (g_ui.view == TD3_VIEW_SEQ) {
                /* Toggle Classic TD-3 TIME MODE Write! */
                g_seq.mode = (g_seq.mode == TD3_MODE_TIME_WR) ? TD3_MODE_PAT_GRID : TD3_MODE_TIME_WR;
                if (g_seq.mode == TD3_MODE_TIME_WR) g_seq.edit_step = 0u;
                app_say("MODE", td3_mode_name(g_seq.mode));
            }
            g_ui.dirty_mask = 3u;
        } else if (k == B_ENV) {
            if (g_ui.view == TD3_VIEW_SEQ) {
                /* Toggle ACCENT on current edit step */
                td3_step_t *st = &pat->steps[g_seq.edit_step % pat_len];
                st->flags ^= TD3_SF_ACCENT;
                st->flags &= (uint8_t)~TD3_SF_REST;
                g_seq.dirty = 1u;
                app_say("ACCENT", (st->flags & TD3_SF_ACCENT) ? "ON" : "OFF");
            } else {
                /* Instant DISTORTION ON/OFF toggle from anywhere! */
                g_cfg.dist_on ^= 1u;
                g_seq.dirty = 1u;
                app_say("DISTORTION", g_cfg.dist_on ? "ON" : "OFF");
            }
            g_ui.dirty_mask = 3u;
        } else if (k == B_LFO) {
            if (g_ui.view == TD3_VIEW_SEQ) {
                /* Toggle SLIDE on current edit step */
                td3_step_t *st = &pat->steps[g_seq.edit_step % pat_len];
                st->flags ^= TD3_SF_SLIDE;
                st->flags &= (uint8_t)~TD3_SF_REST;
                g_seq.dirty = 1u;
                app_say("SLIDE", (st->flags & TD3_SF_SLIDE) ? "ON" : "OFF");
            } else if (g_ui.view == TD3_VIEW_DIST) {
                /* Toggle Extended Accent Sweep Mod */
                g_cfg.mod_accent_sweep ^= 1u;
                g_seq.dirty = 1u;
                app_say("ACC SWEEP", g_cfg.mod_accent_sweep ? "HIGH" : "STD");
            } else {
                /* Toggle A/B section chaining (32-step acid phrase!) */
                g_seq.chain_ab ^= 1u;
                app_say("CHAIN A+B", g_seq.chain_ab ? "ON" : "OFF");
            }
            g_ui.dirty_mask = 3u;
        } else if (k == B_ARP) {
            if (shift) {
                /* SHIFT + ARP: COPY current pattern */
                td3_seq_copy_pattern(&g_seq, &g_bank, g_seq.cur_pat);
                app_say("PATTERN", "COPIED");
            } else {
                /* Authentic Behringer TD-3 RAND: instant acid pattern generator! */
                td3_seq_randomize(&g_seq, &g_bank, g_seq.cur_pat, g_cfg.rand_scale);
                app_say("RAND ACID", td3_scale_name(g_cfg.rand_scale));
            }
            g_ui.dirty_mask = 3u;
        } else if (k == B_SAVE) {
            save_all();
            g_ui.dirty_mask = 3u;
        } else if (k == B_OCTDN || k == B_OCTUP) {
            int32_t dir = (k == B_OCTUP) ? 1 : -1;
            char tb[12];
            if (shift) {
                /* SHIFT + OCT-/+: Pattern Transpose Down / Up! */
                g_cfg.transpose = (int8_t)clamp((int32_t)g_cfg.transpose + dir, -12, 12);
                g_seq.dirty = 1u;
                td_int(g_cfg.transpose, tb);
                app_say("TRANSPOSE", tb);
            } else if (g_ui.view == TD3_VIEW_SEQ) {
                /* Transpose selected step by +/- 1 octave (TD-3 UP/DOWN!) */
                td3_step_t *st = &pat->steps[g_seq.edit_step % pat_len];
                st->note = (uint8_t)clamp((int32_t)st->note + dir * 12, 24, 72);
                g_seq.dirty = 1u;
                td_note(st->note, tb);
                app_say("STEP OCT", tb);
            } else {
                g_cfg.kbd_octave = (int8_t)clamp((int32_t)g_cfg.kbd_octave + dir, -2, 2);
                g_seq.dirty = 1u;
                td_int(g_cfg.kbd_octave, tb);
                app_say("OCTAVE", tb);
            }
            g_ui.dirty_mask = 3u;
        }
    }

    /* ---- 3. 7 Continuous Rotary Encoders ---- */
    /* SELECT encoder: Pattern Browse (HOME/FX), Step Cursor (SEQ), Menu Scroll (GLO) */
    if ((e = plat_enc(EN_SELECT)) != 0) {
        if (g_ui.view == TD3_VIEW_SEQ) {
            int32_t ns = ((int32_t)g_seq.edit_step + e) % (int32_t)pat_len;
            if (ns < 0) ns += (int32_t)pat_len;
            g_seq.edit_step = (uint8_t)ns;
        } else if (g_ui.view == TD3_VIEW_GLO) {
            g_ui.glo_cursor = (uint8_t)clamp((int32_t)g_ui.glo_cursor + (e > 0 ? 1 : -1), 0, (int32_t)GLO_NITEMS - 1);
        } else {
            int32_t np = ((int32_t)g_cfg.pattern + e) % (int32_t)TD3_NUM_PATTERNS;
            if (np < 0) np += (int32_t)TD3_NUM_PATTERNS;
            char pb[12];
            td3_seq_select_pattern(&g_seq, &g_cfg, (uint8_t)np);
            td3_pat_label((uint8_t)np, pb);
            app_say("PATTERN", pb);
        }
        g_ui.dirty_mask = 3u;
    }

    /* PRESETS encoder: TEMPO (BPM 40..240), or SHIFT+PRESETS = Master TUNE (+/-1200 cents) */
    if ((e = plat_enc(EN_PRESET)) != 0) {
        if (shift) {
            g_cfg.tune = (int16_t)clamp((int32_t)g_cfg.tune + e * 10, -1200, 1200);
            touch_knob(5, "TUNE", g_cfg.tune, "C");
        } else {
            g_cfg.bpm_x10 = step_u16(g_cfg.bpm_x10, e * 10, 400u, 2400u);
            touch_knob(6, "TEMPO", (int32_t)(g_cfg.bpm_x10 / 10u), " BPM");
        }
    }

    /* ALGO encoder: ACCENT knob globally (or Step Select in SEQ!) */
    if ((e = plat_enc(EN_ALGO)) != 0) {
        if (g_ui.view == TD3_VIEW_SEQ) {
            int32_t ns = ((int32_t)g_seq.edit_step + e) % (int32_t)pat_len;
            if (ns < 0) ns += (int32_t)pat_len;
            g_seq.edit_step = (uint8_t)ns;
            g_ui.dirty_mask = 3u;
        } else {
            g_cfg.accent = step_u16(g_cfg.accent, e * 20, 0u, 1000u);
            touch_knob(4, "ACCENT", (int32_t)(g_cfg.accent / 10u), "%");
        }
    }

    /* KNOB 1..4: Context-aware TD-3 parameter banks! */
    if (g_ui.view == TD3_VIEW_MAIN) {
        if ((e = plat_enc(EN_K1)) != 0) {
            g_cfg.cutoff = step_u16(g_cfg.cutoff, e * 20, 0u, 1000u);
            touch_knob(0, "CUTOFF", (int32_t)(g_cfg.cutoff / 10u), "%");
        }
        if ((e = plat_enc(EN_K2)) != 0) {
            g_cfg.resonance = step_u16(g_cfg.resonance, e * 20, 0u, 1000u);
            touch_knob(1, "RESONANCE", (int32_t)(g_cfg.resonance / 10u), "%");
        }
        if ((e = plat_enc(EN_K3)) != 0) {
            g_cfg.env_mod = step_u16(g_cfg.env_mod, e * 20, 0u, 1000u);
            touch_knob(2, "ENV MOD", (int32_t)(g_cfg.env_mod / 10u), "%");
        }
        if ((e = plat_enc(EN_K4)) != 0) {
            g_cfg.decay = step_u16(g_cfg.decay, e * 20, 0u, 1000u);
            touch_knob(3, "DECAY", (int32_t)(g_cfg.decay / 10u), "%");
        }
    } else if (g_ui.view == TD3_VIEW_DIST) {
        if ((e = plat_enc(EN_K1)) != 0) {
            g_cfg.dist_drive = step_u16(g_cfg.dist_drive, e * 20, 0u, 1000u);
            touch_knob(0, "DISTORTION", (int32_t)(g_cfg.dist_drive / 10u), "%");
        }
        if ((e = plat_enc(EN_K2)) != 0) {
            g_cfg.dist_tone = step_u16(g_cfg.dist_tone, e * 20, 0u, 1000u);
            touch_knob(1, "TONE", (int32_t)(g_cfg.dist_tone / 10u), "%");
        }
        if ((e = plat_enc(EN_K3)) != 0) {
            g_cfg.dist_level = step_u16(g_cfg.dist_level, e * 20, 0u, 1000u);
            touch_knob(2, "LEVEL", (int32_t)(g_cfg.dist_level / 10u), "%");
        }
        if ((e = plat_enc(EN_K4)) != 0) {
            g_cfg.mod_sub = (uint8_t)clamp((int32_t)g_cfg.mod_sub + (e > 0 ? 1 : -1), 0, 3);
            touch_knob(3, "SUB OSC", g_cfg.mod_sub, "");
        }
    } else if (g_ui.view == TD3_VIEW_SEQ) {
        td3_step_t *st = &pat->steps[g_seq.edit_step % pat_len];
        if ((e = plat_enc(EN_K1)) != 0) {
            st->note = (uint8_t)clamp((int32_t)st->note + e, 24, 72);
            st->flags &= (uint8_t)~TD3_SF_REST;
            g_seq.dirty = 1u;
            g_ui.dirty_mask = 3u;
        }
        if ((e = plat_enc(EN_K2)) != 0) {
            st->note = (uint8_t)clamp((int32_t)st->note + (e > 0 ? 12 : -12), 24, 72);
            g_seq.dirty = 1u;
            g_ui.dirty_mask = 3u;
        }
        if ((e = plat_enc(EN_K3)) != 0) {
            /* Cycle NOTE -> TIE -> REST */
            uint8_t cur = (st->flags & TD3_SF_REST) ? 2u : ((st->flags & TD3_SF_TIE) ? 1u : 0u);
            uint8_t nxt = (uint8_t)((cur + (e > 0 ? 1u : 2u)) % 3u);
            st->flags &= (uint8_t)~(TD3_SF_REST | TD3_SF_TIE);
            if (nxt == 1u) st->flags |= TD3_SF_TIE;
            if (nxt == 2u) st->flags |= TD3_SF_REST;
            g_seq.dirty = 1u;
            g_ui.dirty_mask = 3u;
        }
        if ((e = plat_enc(EN_K4)) != 0) {
            /* Cycle Accent / Slide combinations: 0 -> A -> S -> A+S */
            uint8_t as = st->flags & (TD3_SF_ACCENT | TD3_SF_SLIDE);
            as = (uint8_t)((as + (e > 0 ? 1u : 3u)) & 3u);
            st->flags = (uint8_t)((st->flags & ~(TD3_SF_ACCENT | TD3_SF_SLIDE | TD3_SF_REST)) | as);
            g_seq.dirty = 1u;
            g_ui.dirty_mask = 3u;
        }
    } else if (g_ui.view == TD3_VIEW_GLO) {
        int32_t d = plat_enc(EN_K1) + plat_enc(EN_K2) + plat_enc(EN_K3) + plat_enc(EN_K4);
        if (d != 0)
            adjust_global_item(d);
    }

    g_prev_keys = keys;
    g_prev_btn = btn;
}

/* --------------------------------------------------- Hardware LED Choreography --- */
static void update_leds(uint32_t now_ms)
{
    static const uint8_t WK[16] = PLAT_WHITE_KEYS;
    uint32_t b_lit = 0u, b_dim = 0u;
    uint32_t k_lit = g_prev_keys, k_dim = 0u;
    const td3_pattern_t *pat = &g_bank.patterns[g_seq.cur_pat % TD3_NUM_PATTERNS];
    uint8_t len = pat->length ? pat->length : 16u;

    /* Active view button lit brightly */
    if (g_ui.view == TD3_VIEW_MAIN) b_lit |= 1u << B_HOME;
    if (g_ui.view == TD3_VIEW_DIST) b_lit |= 1u << B_FX;
    if (g_ui.view == TD3_VIEW_SEQ)  b_lit |= 1u << B_SEQ;
    if (g_ui.view == TD3_VIEW_GLO)  b_lit |= 1u << B_GLO;

    /* Hardware synth status indicators */
    if (g_cfg.dist_on)  b_lit |= 1u << B_ENV;    /* ENV LED = Distortion ON */
    if (g_cfg.waveform) b_lit |= 1u << B_EDIT;   /* EDIT LED = Square wave */
    if (g_seq.chain_ab) b_lit |= 1u << B_LFO;    /* LFO LED = A+B chain */
    if (g_seq.live_rec_armed || g_seq.mode == TD3_MODE_PITCH_WR)
        b_lit |= 1u << B_REC;
    if (g_seq.dirty || now_ms < g_save_flash_until)
        b_lit |= 1u << B_SAVE;

    /* PLAY button: green while running, flashes red on downbeat! */
    if (g_seq.playing) {
        if (g_seq.bar_led && g_seq.beat_led > 2u)
            b_lit |= 1u << B_PLAY;               /* Red downbeat flash */
        else
            b_lit |= LED_PLAY_GREEN;             /* Solid acid green playhead */
    }

    /* 16 White Keys double as the 16-step TD-3 LED chase strip! */
    for (uint32_t s = 0; s < len && s < 16u; s++) {
        uint32_t bit = 1u << WK[s];
        if (g_seq.playing && g_seq.cur_step == s)
            k_lit |= bit;
        else if (g_ui.view == TD3_VIEW_SEQ && g_seq.edit_step == s)
            k_lit |= bit;
        else if (!(pat->steps[s].flags & TD3_SF_REST))
            k_dim |= bit;
    }

    /* Gentle ambient dim glow on unlit buttons so panel is readable in a dark booth! */
    b_dim = ((1u << NB) - 1u) & ~b_lit;
    plat_lights(b_lit, k_lit, b_dim, k_dim, 1);
}

/* ----------------------------------------------------- Main UI Loop (~60 Hz) --- */
void app_ui_init(void)
{
    touch_on(1);
    lcd_fill(0, 0, 240, 240, C_TD_BG);
    g_ui.dirty_mask = 3u;
}

void app_input_only(void)
{
    handle_input();
}

void app_frame(void)
{
    static uint8_t last_step = 0xFFu;
    static uint8_t last_pat  = 0xFFu;
    static int32_t last_note = -99;
    static uint8_t last_beat = 0u;
    uint32_t now = plat_ms();

    handle_input();

    /* Decay tempo beat LED smoothly at ~60 Hz */
    if (g_seq.beat_led > 0u) {
        g_seq.beat_led--;
        if (g_seq.beat_led == 0u)
            g_ui.dirty_mask |= 1u;
    }

    /* Smart dirty-region redraw triggers (fast SPI updates, zero unnecessary blits!) */
    if (g_seq.cur_step != last_step || g_seq.cur_pat != last_pat) {
        last_step = g_seq.cur_step;
        last_pat  = g_seq.cur_pat;
        g_ui.dirty_mask = 3u;
    }
    if (g_meter.current_note != last_note || g_seq.beat_led != last_beat) {
        last_note = g_meter.current_note;
        last_beat = g_seq.beat_led;
        g_ui.dirty_mask |= 1u;
        if (g_ui.view == TD3_VIEW_MAIN)
            g_ui.dirty_mask |= 2u;       /* Smiley pulse & step strip */
    }
    if (g_ui.view == TD3_VIEW_DIST && g_meter.scope_seq != g_ui.last_scope_seq) {
        g_ui.last_scope_seq = g_meter.scope_seq;
        g_ui.dirty_mask |= 2u;           /* Refresh live oscilloscope */
    }
    if (g_ui.toast_until && now >= g_ui.toast_until) {
        g_ui.toast_until = 0u;
        g_ui.dirty_mask |= 1u;
    }
    if (g_ui.active_knob_until && now >= g_ui.active_knob_until) {
        g_ui.active_knob_until = 0u;
        g_ui.active_knob = 0xFFu;
        g_ui.dirty_mask = 3u;
    }

    /* Screen reader heartbeat */
    if (ann_on() && ann_where()) {
        char buf[64], pb[12];
        td3_pat_label(g_seq.cur_pat, pb);
        buf[0] = 0;
        td_cat(buf, "TD 3 AM. PATTERN "); td_cat(buf, pb);
        td_cat(buf, ". "); td_cat(buf, g_cfg.waveform ? "SQUARE" : "SAWTOOTH");
        td_cat(buf, ". DISTORTION "); td_cat(buf, g_cfg.dist_on ? "ON" : "OFF");
        ann_say(buf, 0, ANN_NOW);
    }
    ann_tick(now);

    update_leds(now);
    td3_ui_draw(&g_ui, &g_cfg, &g_bank, &g_seq, &g_meter, now);
}

/* -------------------------------------------------------- Companion Hooks --- */
int app_file_busy(void) { return g_seq.playing ? 1 : 0; }

void app_file_changed(uint32_t obj)
{
    if (obj == OBJ_SETTINGS || obj == OBJ_BANK) {
        load_all();
        g_ui.dirty_mask = 3u;
    }
}

/* ----------------------------------------------------- Host Simulator Checks --- */
#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "view"))          *got = g_ui.view;
    else if (!strcmp(what, "playing"))  *got = g_seq.playing;
    else if (!strcmp(what, "step"))     *got = g_seq.cur_step;
    else if (!strcmp(what, "edit_step")) *got = g_seq.edit_step;
    else if (!strcmp(what, "pattern"))  *got = g_seq.cur_pat;
    else if (!strcmp(what, "cutoff"))   *got = g_cfg.cutoff;
    else if (!strcmp(what, "reso"))     *got = g_cfg.resonance;
    else if (!strcmp(what, "envmod"))   *got = g_cfg.env_mod;
    else if (!strcmp(what, "decay"))    *got = g_cfg.decay;
    else if (!strcmp(what, "accent"))   *got = g_cfg.accent;
    else if (!strcmp(what, "wave"))     *got = g_cfg.waveform;
    else if (!strcmp(what, "dist_on"))  *got = g_cfg.dist_on;
    else if (!strcmp(what, "dist_drive")) *got = g_cfg.dist_drive;
    else if (!strcmp(what, "dist_tone"))  *got = g_cfg.dist_tone;
    else if (!strcmp(what, "bpm"))      *got = g_cfg.bpm_x10 / 10;
    else if (!strcmp(what, "note"))     *got = g_meter.current_note;
    else if (!strcmp(what, "dirty"))    *got = g_seq.dirty;
    else if (!strcmp(what, "mode"))     *got = g_seq.mode;
    else return 0;
    return 1;
}
#endif
