/* SPDX-License-Identifier: MPL-2.0
 * TD-3-AM Custom Firmware for M-VAVE FM-1
 * Core application integration: audio ISR, hardware controls, living Smiley micro-interactions,
 * 3-tier LED choreography, Acid Rave mode, Acid Simon 303 game, MIDI & flash store.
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
static uint8_t  g_key_note[NKEYS];       /* Exact MIDI note triggered per key (clean release across octaves) */
static uint8_t  g_key_active[NKEYS];
static uint32_t g_save_flash_until;
static uint8_t  g_prev_play_step = 0xFFu;

/* Acid Simon 303 C-Minor Acid Scale mapped onto first 8 white keys (WK[0..7]) */
static const uint8_t SIMON_NOTES[8] = {36, 38, 39, 41, 43, 44, 46, 48};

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
    g_ui.wave_anim = g_cfg.waveform ? 8u : 0u;
    g_ui.dist_anim = g_cfg.dist_on ? 8u : 0u;
}

static void save_all(void)
{
    uint32_t now = plat_ms();
    int r1 = plat_store_save(OBJ_SETTINGS, &g_cfg, sizeof g_cfg);
    int r2 = plat_store_save(OBJ_BANK, &g_bank, sizeof g_bank);
    if (r1 == 0 && r2 == 0) {
        g_seq.dirty = 0u;
        g_save_flash_until = now + 600u;
        td3_ui_expr(&g_ui, TD3_EXPR_HAPPY, 650u, now);
        td3_ui_led_fx(&g_ui, TD3_LED_FX_SAVE, 650u, now);
        app_say("SAVED", "FLASH OK");
    } else {
        td3_ui_expr(&g_ui, TD3_EXPR_DIZZY, 600u, now);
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

/* ----------------------------------------------------- Acid Simon 303 Game --- */
static uint8_t simon_pick_pad(uint8_t step, uint8_t prev)
{
    /* Musical C-minor acid bassline generator: anchors on root/5th/octave with groovy motion! */
    static const uint8_t WEIGHTED[16] = {0, 0, 0, 2, 3, 4, 4, 6, 7, 7, 1, 2, 4, 5, 6, 7};
    uint32_t r = rng_next(&g_seq);
    if (step == 0u)
        return (r & 3u) ? 0u : 7u;       /* Start strong on root C2 or octave C3 */
    uint8_t p = WEIGHTED[r & 15u];
    if (p == prev && ((r >> 4) & 3u) != 0u)
        p = WEIGHTED[(r >> 6) & 15u];
    return p;
}

static void simon_start(uint32_t now)
{
    if (g_seq.playing)
        td3_seq_stop(&g_seq, &g_dsp, &g_cfg, td3_midi_tx);
    td3_dsp_note_off(&g_dsp);
    g_seq.rng ^= (now * 2654435761u) ^ 0xAC1D0303u;
    g_ui.view = TD3_VIEW_SIMON;
    g_ui.simon_state = TD3_SIMON_WATCH;
    g_ui.simon_len = 3u;
    g_ui.simon_pos = 0u;
    g_ui.simon_score = 0u;
    g_ui.simon_lit = 0xFFu;
    g_ui.simon_lit_until = 0u;
    g_ui.simon_timer = now + 420u;
    for (uint32_t i = 0; i < 16u; i++)
        g_ui.simon_seq[i] = simon_pick_pad((uint8_t)i, i > 0u ? g_ui.simon_seq[i - 1u] : 0u);
    td3_ui_gaze(&g_ui, 0, 45, now);
    g_ui.dirty_mask = 3u;
}

static void simon_save_to_pattern(uint32_t now)
{
    td3_pattern_t *pat = &g_bank.patterns[g_seq.cur_pat % TD3_NUM_PATTERNS];
    uint8_t len = g_ui.simon_len;
    if (len < 1u) len = 1u;
    if (len > 16u) len = 16u;
    pat->length = len;
    pat->triplet = 0u;
    for (uint32_t i = 0; i < 16u; i++) {
        if (i < len) {
            uint8_t pad = g_ui.simon_seq[i] & 7u;
            uint8_t prev = i > 0u ? (g_ui.simon_seq[i - 1u] & 7u) : pad;
            uint8_t fl = 0u;
            if (i == 0u || pad == 7u || (i % 4u) == 0u) fl |= TD3_SF_ACCENT;
            if (i > 0u && ((pad > prev ? pad - prev : prev - pad) >= 4u)) fl |= TD3_SF_SLIDE;
            pat->steps[i].note = SIMON_NOTES[pad];
            pat->steps[i].flags = fl;
        } else {
            pat->steps[i].note = 36u;
            pat->steps[i].flags = TD3_SF_REST;
        }
    }
    g_seq.dirty = 1u;
    td3_ui_expr(&g_ui, TD3_EXPR_HAPPY, 650u, now);
    td3_ui_led_fx(&g_ui, TD3_LED_FX_SAVE, 600u, now);
    app_say("SIMON ->", "PATTERN!");
    g_ui.dirty_mask = 3u;
}

static void simon_tick(uint32_t now)
{
    if (g_ui.view != TD3_VIEW_SIMON)
        return;

    /* Release visual highlight & audio gate when pad flash expires */
    if (g_ui.simon_lit < 8u && g_ui.simon_lit_until && now >= g_ui.simon_lit_until) {
        g_ui.simon_lit = 0xFFu;
        g_ui.simon_lit_until = 0u;
        if (g_ui.simon_state == TD3_SIMON_WATCH)
            td3_dsp_note_off(&g_dsp);
        g_ui.dirty_mask = 3u;
    }

    if (g_ui.simon_state == TD3_SIMON_WATCH) {
        if (now >= g_ui.simon_timer) {
            if (g_ui.simon_pos < g_ui.simon_len) {
                uint8_t pad = g_ui.simon_seq[g_ui.simon_pos] & 7u;
                uint8_t acc = (g_ui.simon_pos == 0u || pad == 7u) ? 1u : 0u;
                int32_t step_ms = 410 - (int32_t)g_ui.simon_score * 18;
                if (step_ms < 210) step_ms = 210;
                g_ui.simon_lit = pad;
                g_ui.simon_lit_until = now + (uint32_t)(step_ms * 65 / 100);
                g_ui.simon_timer = now + (uint32_t)step_ms;
                td3_dsp_note_on(&g_dsp, SIMON_NOTES[pad], acc, 0u);
                td3_ui_gaze(&g_ui, (int16_t)(-84 + (int32_t)pad * 24), 55, now);
                g_ui.simon_pos++;
                g_ui.dirty_mask = 3u;
            } else {
                g_ui.simon_state = TD3_SIMON_PLAY;
                g_ui.simon_pos = 0u;
                g_ui.simon_lit = 0xFFu;
                td3_dsp_note_off(&g_dsp);
                td3_ui_gaze(&g_ui, 0, 40, now);
                g_ui.dirty_mask = 3u;
            }
        }
    } else if (g_ui.simon_state == TD3_SIMON_WIN) {
        if (now >= g_ui.simon_timer) {
            if (g_ui.simon_len < 16u)
                g_ui.simon_len++;
            g_ui.simon_seq[g_ui.simon_len - 1u] = simon_pick_pad(g_ui.simon_len - 1u,
                                                                 g_ui.simon_seq[g_ui.simon_len - 2u]);
            g_ui.simon_state = TD3_SIMON_WATCH;
            g_ui.simon_pos = 0u;
            g_ui.simon_lit = 0xFFu;
            g_ui.simon_timer = now + 320u;
            td3_dsp_note_off(&g_dsp);
            g_ui.dirty_mask = 3u;
        }
    } else if (g_ui.simon_state == TD3_SIMON_FAIL) {
        /* Silence comic pitch drop after 450 ms */
        if (g_ui.simon_timer && now >= g_ui.simon_timer) {
            td3_dsp_note_off(&g_dsp);
            g_ui.simon_timer = 0u;
        }
    }
}

static void simon_press_pad(uint8_t pad, uint32_t now)
{
    if (g_ui.simon_state == TD3_SIMON_FAIL) {
        if (g_ui.simon_timer == 0u)
            simon_start(now);
        return;
    }
    if (g_ui.simon_state != TD3_SIMON_PLAY)
        return;

    g_ui.simon_lit = pad;
    g_ui.simon_lit_until = now + 220u;
    td3_ui_gaze(&g_ui, (int16_t)(-84 + (int32_t)pad * 24), 55, now);

    if (pad == g_ui.simon_seq[g_ui.simon_pos]) {
        /* Nailed it! */
        uint8_t acc = (g_ui.simon_pos + 1u >= g_ui.simon_len) ? 1u : 0u;
        td3_dsp_note_on(&g_dsp, SIMON_NOTES[pad], acc, 0u);
        g_ui.simon_pos++;
        td3_ui_spark(&g_ui, 180u, now);
        if (g_ui.simon_pos >= g_ui.simon_len) {
            g_ui.simon_score++;
            if (g_ui.simon_score > g_ui.simon_best)
                g_ui.simon_best = g_ui.simon_score;
            g_ui.simon_state = TD3_SIMON_WIN;
            g_ui.simon_timer = now + 850u;
            td3_ui_expr(&g_ui, TD3_EXPR_HAPPY, 800u, now);
            td3_ui_led_fx(&g_ui, TD3_LED_FX_WIN, 800u, now);
        }
    } else {
        /* Missed! Classic comic 303 downward pitch slide ("wah-waaaah")! */
        td3_dsp_note_on(&g_dsp, SIMON_NOTES[pad] + 5, 1u, 0u);
        td3_dsp_note_on(&g_dsp, SIMON_NOTES[pad] - 11, 0u, 1u);
        g_ui.simon_state = TD3_SIMON_FAIL;
        g_ui.simon_timer = now + 460u;
        td3_ui_expr(&g_ui, TD3_EXPR_DIZZY, 1200u, now);
        td3_ui_led_fx(&g_ui, TD3_LED_FX_DIST, 450u, now);
    }
    g_ui.dirty_mask = 3u;
}

/* ----------------------------------------------------- Parameter Helpers --- */
static uint16_t step_u16(uint16_t v, int32_t delta, uint16_t lo, uint16_t hi)
{
    int32_t nv = (int32_t)v + delta;
    if (nv < (int32_t)lo) nv = (int32_t)lo;
    if (nv > (int32_t)hi) nv = (int32_t)hi;
    return (uint16_t)nv;
}

static void touch_knob(uint8_t idx, const char *name, int32_t pct_or_val, const char *suffix, uint16_t bar_val)
{
    char buf[16], num[12];
    uint32_t now = plat_ms();
    static const int16_t KNOB_GX[7] = {-75, -35,  35,  75, -90, -80,  0};
    static const int16_t KNOB_GY[7] = {-65, -65, -65, -65,   5,  10, -85};

    g_ui.active_knob = idx;
    g_ui.active_knob_until = now + 900u;
    g_ui.knob_bar_val = bar_val;
    g_ui.knob_bar_until = now + 480u;
    if (idx < 7u)
        td3_ui_gaze(&g_ui, KNOB_GX[idx], KNOB_GY[idx], now);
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
    case 0:
        g_seq.mode = (g_seq.mode == TD3_MODE_TRACK_PLAY) ? TD3_MODE_PAT_PLAY : TD3_MODE_TRACK_PLAY;
        app_say("MODE", td3_mode_name(g_seq.mode));
        break;
    case 1: {
        int32_t grp = ((int32_t)(g_seq.cur_pat >> 4) + (d > 0 ? 1 : -1)) & 3;
        uint8_t np = (uint8_t)((grp << 4) | (g_seq.cur_pat & 0x0Fu));
        td3_seq_select_pattern(&g_seq, &g_cfg, np);
        td3_pat_label(np, buf);
        app_say("GROUP", buf);
        break;
    }
    case 2: {
        int32_t t = clamp((int32_t)g_cfg.track + (d > 0 ? 1 : -1), 0, (int32_t)TD3_NUM_TRACKS - 1);
        g_cfg.track = (uint8_t)t;
        td_int(t + 1, num);
        app_say("TRACK", num);
        break;
    }
    case 3: {
        int32_t nl = clamp((int32_t)pat->length + (d > 0 ? 1 : -1), 1, 16);
        pat->length = (uint8_t)nl;
        td_int(nl, num);
        app_say("LENGTH", num);
        break;
    }
    case 4:
        pat->triplet ^= 1u;
        pat->length = pat->triplet ? 12u : 16u;
        app_say("TRIPLET", pat->triplet ? "ON 12" : "OFF 16");
        break;
    case 5: {
        int32_t sw = clamp((int32_t)pat->swing + d * 2, 0, 50);
        pat->swing = (uint8_t)sw;
        td_int(sw, buf); td_cat(buf, "%");
        app_say("SWING", buf);
        break;
    }
    case 6: {
        int32_t s = clamp((int32_t)g_cfg.sync_mode + (d > 0 ? 1 : -1), 0, 4);
        g_cfg.sync_mode = (uint8_t)s;
        app_say("SYNC", td3_sync_name(g_cfg.sync_mode));
        break;
    }
    case 7: {
        int32_t ch = clamp((int32_t)g_cfg.midi_ch + (d > 0 ? 1 : -1), 0, 15);
        g_cfg.midi_ch = (uint8_t)ch;
        td_int(ch + 1, num);
        app_say("MIDI CH", num);
        break;
    }
    case 8:
        g_cfg.midi_out ^= 1u;
        app_say("MIDI OUT", g_cfg.midi_out ? "ON" : "OFF");
        break;
    case 9: {
        int32_t sc = ((int32_t)g_cfg.rand_scale + (d > 0 ? 1 : -1) + (int32_t)TD3_NUM_SCALES) % (int32_t)TD3_NUM_SCALES;
        g_cfg.rand_scale = (uint8_t)sc;
        app_say("SCALE", td3_scale_name(g_cfg.rand_scale));
        break;
    }
    case 10:
        g_cfg.ble_off ^= 1u;
        plat_ble_enable(!g_cfg.ble_off);
        app_say("BLE MIDI", g_cfg.ble_off ? "OFF" : "ON");
        break;
    default: break;
    }
    g_seq.dirty = 1u;
    g_ui.dirty_mask = 3u;
}

static void start_boot_anim(uint32_t now)
{
    g_ui.boot_start_ms = now;
    g_ui.boot_until = now + 1350u;
    g_ui.boot_step = 0u;
    g_ui.dirty_mask = 3u;
}

/* -------------------------------------------------------- Hardware Input --- */
static void handle_input(void)
{
    uint32_t keys, btn = plat_buttons(), k;
    uint32_t now = plat_ms();
    int32_t e;
    int shift = (btn >> B_SEL) & 1u;     /* SEL acts as TD-3 FUNCTION / SHIFT modifier */
    td3_pattern_t *pat = &g_bank.patterns[g_seq.cur_pat % TD3_NUM_PATTERNS];
    uint8_t pat_len = pat->length ? pat->length : 16u;
    static const uint8_t WK[16] = PLAT_WHITE_KEYS;

    touch_poll();
    keys = touch_keys();

    /* Any key or button press skips the boot wake-up animation immediately! */
    if (g_ui.boot_until && now < g_ui.boot_until) {
        if ((keys & ~g_prev_keys) || (btn & ~g_prev_btn)) {
            g_ui.boot_until = 0u;
            td3_dsp_note_off(&g_dsp);
            g_ui.dirty_mask = 3u;
        }
        g_prev_keys = keys;
        g_prev_btn = btn;
        return;
    }

    /* Live Acid Drop Performance Macro: hold SEL + PLAY while playing! */
    {
        int want_riser = (g_seq.playing && shift && ((btn >> B_PLAY) & 1u) && g_ui.view != TD3_VIEW_SIMON);
        if (want_riser) {
            if (!g_ui.riser_active) {
                g_ui.riser_active = 1u;
                g_ui.riser_pct = 5u;
            } else if (g_ui.riser_pct < 100u) {
                g_ui.riser_pct = (uint8_t)(g_ui.riser_pct + 2u > 100u ? 100u : g_ui.riser_pct + 2u);
            }
            g_dsp.riser_target = 1.0f;
            g_ui.last_input_ms = now;
            g_ui.dirty_mask = 3u;
        } else if (g_ui.riser_active) {
            /* DROP IT!! Release tension -> slam back into acid bassline! */
            g_ui.riser_active = 0u;
            g_ui.riser_pct = 0u;
            g_dsp.riser_target = 0.0f;
            td3_ui_expr(&g_ui, TD3_EXPR_SHOCK, 360u, now);
            td3_ui_spark(&g_ui, 420u, now);
            td3_ui_led_fx(&g_ui, TD3_LED_FX_DROP, 260u, now);
            app_say("ACID", "DROP!");
            g_ui.dirty_mask = 3u;
        }
    }

    /* ---- 1. 27-Key Silicone Piano Keyboard + Expressive Aftertouch ---- */
    uint8_t max_press = 0u;
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        int down = (keys & bit) && !(g_prev_keys & bit);
        int up   = !(keys & bit) && (g_prev_keys & bit);

        if (keys & bit) {
            uint8_t pr = touch_pressure(k);
            if (pr > max_press) max_press = pr;
        }

        if (down) {
            g_ui.last_input_ms = now;

            /* Inside Acid Simon 303 game: first 8 white keys play the 8 acid pads! */
            if (g_ui.view == TD3_VIEW_SIMON) {
                for (uint32_t wi = 0; wi < 8u; wi++) {
                    if (WK[wi] == (uint8_t)k) {
                        simon_press_pad((uint8_t)wi, now);
                        break;
                    }
                }
                continue;
            }

            /* SHIFT + White Keys 1..16: Instant Pattern Jump (1A..8B) or Step Select in SEQ */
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
                            td3_ui_gaze(&g_ui, (int16_t)(-90 + (int32_t)wi * 12), 60, now);
                            app_say("PATTERN", pb);
                            g_ui.dirty_mask = 3u;
                        }
                        break;
                    }
                }
                continue;
            }

            /* Classic TD-3 TIME MODE: White Key 1 = NOTE, 2 = TIE, 3 = REST */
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

            /* Normal live playing / Pitch Write / Grid Edit / Live Overdub! */
            int32_t note = 53 + (int32_t)k + 12 * (int32_t)g_cfg.kbd_octave;
            uint8_t vel = (uint8_t)touch_vel(k);
            if (vel == 0u) vel = 96u;
            g_key_note[k] = (uint8_t)clamp(note, 12, 96);
            g_key_active[k] = 1u;
            /* Living Smiley tracks your finger across the 27 keys & sparks on hard hits! */
            td3_ui_gaze(&g_ui, (int16_t)(((int32_t)k - 13) * 100 / 13), 55, now);
            if (vel >= g_cfg.accent_vel_thresh)
                td3_ui_spark(&g_ui, 240u, now);
            td3_seq_live_key_on(&g_seq, &g_dsp, &g_cfg, &g_bank, g_key_note[k], vel, td3_midi_tx);
            g_ui.dirty_mask = 3u;
        } else if (up) {
            if (g_ui.view == TD3_VIEW_SIMON && g_ui.simon_state == TD3_SIMON_PLAY) {
                td3_dsp_note_off(&g_dsp);
            } else if (g_key_active[k]) {
                g_key_active[k] = 0u;
                td3_seq_live_key_off(&g_seq, &g_dsp, &g_cfg, g_key_note[k], td3_midi_tx);
                g_ui.dirty_mask = 3u;
            }
        }
    }

    /* Feed expressive silicone key pressure (aftertouch) into DSP VCF cutoff + Smiley! */
    if (max_press != g_ui.aftertouch) {
        g_ui.aftertouch = max_press;
        g_dsp.aftertouch_target = (float)max_press * (1.0f / 127.0f);
        if (max_press > 0u) g_ui.last_input_ms = now;
        if (g_ui.view == TD3_VIEW_MAIN || g_ui.view == TD3_VIEW_RAVE)
            g_ui.dirty_mask = 3u;
    }

    /* ---- 2. 14 Panel Function Buttons ---- */
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (g_prev_btn & bit))
            continue;
        g_ui.last_input_ms = now;

        if (k == B_HOME) {
            if (shift) {
                /* SEL + HOME: Toggle Full-Screen Giant Acid Smiley RAVE MODE! */
                if (g_ui.view == TD3_VIEW_SIMON) td3_dsp_note_off(&g_dsp);
                g_ui.view = (g_ui.view == TD3_VIEW_RAVE) ? TD3_VIEW_MAIN : TD3_VIEW_RAVE;
                td3_ui_spark(&g_ui, 350u, now);
                app_say(g_ui.view == TD3_VIEW_RAVE ? "ACID RAVE" : "TD-3-AM",
                        g_ui.view == TD3_VIEW_RAVE ? "MODE!" : "PANEL");
                g_ui.dirty_mask = 3u;
                continue;
            }

            /* Secret Easter Egg: Tap HOME 5 times fast -> 1988 Acid Rave Sunglasses (B-)! */
            if (now - g_ui.home_tap_ms < 480u) {
                g_ui.home_tap_count++;
            } else {
                g_ui.home_tap_count = 1u;
            }
            g_ui.home_tap_ms = now;
            if (g_ui.home_tap_count >= 5u) {
                g_ui.home_tap_count = 0u;
                g_ui.shades_on ^= 1u;
                td3_ui_spark(&g_ui, 500u, now);
                td3_ui_led_fx(&g_ui, TD3_LED_FX_WIN, 550u, now);
                app_say("1988 ACID!", g_ui.shades_on ? "SHADES ON" : "SHADES OFF");
            }

            if (g_ui.view == TD3_VIEW_SIMON) td3_dsp_note_off(&g_dsp);
            g_ui.view = TD3_VIEW_MAIN;
            if (g_seq.mode == TD3_MODE_PITCH_WR || g_seq.mode == TD3_MODE_TIME_WR || g_seq.mode == TD3_MODE_PAT_GRID)
                g_seq.mode = TD3_MODE_PAT_PLAY;
            g_ui.dirty_mask = 3u;
        } else if (k == B_FX) {
            if (g_ui.view == TD3_VIEW_SIMON) td3_dsp_note_off(&g_dsp);
            if (g_ui.view == TD3_VIEW_DIST || shift) {
                g_cfg.dist_on ^= 1u;
                g_seq.dirty = 1u;
                td3_ui_gaze(&g_ui, 90, 5, now);
                td3_ui_led_fx(&g_ui, TD3_LED_FX_DIST, 300u, now);
                if (g_cfg.dist_on) td3_ui_spark(&g_ui, 300u, now);
                app_say("DISTORTION", g_cfg.dist_on ? "ON" : "OFF");
            } else {
                g_ui.view = TD3_VIEW_DIST;
            }
            g_ui.dirty_mask = 3u;
        } else if (k == B_SEQ) {
            if (g_ui.view == TD3_VIEW_SIMON) td3_dsp_note_off(&g_dsp);
            g_ui.view = TD3_VIEW_SEQ;
            if (g_seq.mode == TD3_MODE_PAT_PLAY || g_seq.mode == TD3_MODE_TRACK_PLAY)
                g_seq.mode = TD3_MODE_PAT_GRID;
            g_ui.dirty_mask = 3u;
        } else if (k == B_GLO) {
            if (shift) {
                /* SEL + GLO: Launch Playable ACID SIMON 303 Light-Up Memory Game! */
                simon_start(now);
                app_say("ACID SIMON", "303 GAME!");
            } else {
                if (g_ui.view == TD3_VIEW_SIMON) td3_dsp_note_off(&g_dsp);
                g_ui.view = TD3_VIEW_GLO;
                g_ui.dirty_mask = 3u;
            }
        } else if (k == B_PLAY) {
            if (g_ui.view == TD3_VIEW_SIMON) {
                /* Restart Acid Simon round immediately! */
                simon_start(now);
                continue;
            }
            if (shift && g_seq.playing) {
                /* SEL + PLAY while playing engages the live Acid Drop Riser (handled above)! */
                continue;
            }
            if (g_seq.playing) {
                td3_seq_stop(&g_seq, &g_dsp, &g_cfg, td3_midi_tx);
                app_say("STOP", "");
            } else {
                td3_seq_start(&g_seq, &g_dsp, &g_cfg, &g_bank, td3_midi_tx);
                td3_ui_spark(&g_ui, 260u, now);
                app_say("PLAY", "");
            }
            g_ui.dirty_mask = 3u;
        } else if (k == B_REC) {
            if (g_ui.view == TD3_VIEW_SIMON) continue;
            if (shift) {
                td3_seq_clear_pattern(&g_bank, g_seq.cur_pat);
                g_seq.dirty = 1u;
                td3_ui_expr(&g_ui, TD3_EXPR_DIZZY, 350u, now);
                app_say("PATTERN", "CLEARED");
            } else if (g_ui.view == TD3_VIEW_SEQ) {
                g_seq.mode = (g_seq.mode == TD3_MODE_PITCH_WR) ? TD3_MODE_PAT_GRID : TD3_MODE_PITCH_WR;
                if (g_seq.mode == TD3_MODE_PITCH_WR) g_seq.edit_step = 0u;
                app_say("MODE", td3_mode_name(g_seq.mode));
            } else {
                g_seq.live_rec_armed ^= 1u;
                app_say("LIVE REC", g_seq.live_rec_armed ? "ARMED" : "OFF");
            }
            g_ui.dirty_mask = 3u;
        } else if (k == B_EDIT) {
            if (g_ui.view == TD3_VIEW_SIMON) continue;
            if (shift) {
                td3_seq_paste_pattern(&g_seq, &g_bank, g_seq.cur_pat);
                td3_ui_expr(&g_ui, TD3_EXPR_HAPPY, 350u, now);
                app_say("PATTERN", g_seq.has_clipboard ? "PASTED" : "EMPTY");
            } else if (g_ui.view == TD3_VIEW_MAIN || g_ui.view == TD3_VIEW_RAVE) {
                /* Flip WAVEFORM slide switch SAW <-> SQUARE + cheeky Smiley WINK! */
                g_cfg.waveform ^= 1u;
                g_seq.dirty = 1u;
                td3_ui_gaze(&g_ui, -90, 5, now);
                td3_ui_expr(&g_ui, TD3_EXPR_WINK, 380u, now);
                app_say("WAVEFORM", g_cfg.waveform ? "SQUARE" : "SAWTOOTH");
            } else if (g_ui.view == TD3_VIEW_DIST) {
                g_cfg.mod_overdrive ^= 1u;
                g_seq.dirty = 1u;
                app_say("VCF OD", g_cfg.mod_overdrive ? "ON" : "OFF");
            } else if (g_ui.view == TD3_VIEW_SEQ) {
                g_seq.mode = (g_seq.mode == TD3_MODE_TIME_WR) ? TD3_MODE_PAT_GRID : TD3_MODE_TIME_WR;
                if (g_seq.mode == TD3_MODE_TIME_WR) g_seq.edit_step = 0u;
                app_say("MODE", td3_mode_name(g_seq.mode));
            }
            g_ui.dirty_mask = 3u;
        } else if (k == B_ENV) {
            if (g_ui.view == TD3_VIEW_SIMON) continue;
            if (g_ui.view == TD3_VIEW_SEQ) {
                td3_step_t *st = &pat->steps[g_seq.edit_step % pat_len];
                st->flags ^= TD3_SF_ACCENT;
                st->flags &= (uint8_t)~TD3_SF_REST;
                g_seq.dirty = 1u;
                app_say("ACCENT", (st->flags & TD3_SF_ACCENT) ? "ON" : "OFF");
            } else {
                g_cfg.dist_on ^= 1u;
                g_seq.dirty = 1u;
                td3_ui_gaze(&g_ui, 90, 5, now);
                td3_ui_led_fx(&g_ui, TD3_LED_FX_DIST, 300u, now);
                if (g_cfg.dist_on) td3_ui_spark(&g_ui, 300u, now);
                app_say("DISTORTION", g_cfg.dist_on ? "ON" : "OFF");
            }
            g_ui.dirty_mask = 3u;
        } else if (k == B_LFO) {
            if (g_ui.view == TD3_VIEW_SIMON) continue;
            if (g_ui.view == TD3_VIEW_SEQ) {
                td3_step_t *st = &pat->steps[g_seq.edit_step % pat_len];
                st->flags ^= TD3_SF_SLIDE;
                st->flags &= (uint8_t)~TD3_SF_REST;
                g_seq.dirty = 1u;
                app_say("SLIDE", (st->flags & TD3_SF_SLIDE) ? "ON" : "OFF");
            } else if (g_ui.view == TD3_VIEW_DIST) {
                g_cfg.mod_accent_sweep ^= 1u;
                g_seq.dirty = 1u;
                app_say("ACC SWEEP", g_cfg.mod_accent_sweep ? "HIGH" : "STD");
            } else {
                g_seq.chain_ab ^= 1u;
                app_say("CHAIN A+B", g_seq.chain_ab ? "ON" : "OFF");
            }
            g_ui.dirty_mask = 3u;
        } else if (k == B_ARP) {
            if (g_ui.view == TD3_VIEW_SIMON) continue;
            if (shift) {
                td3_seq_copy_pattern(&g_seq, &g_bank, g_seq.cur_pat);
                app_say("PATTERN", "COPIED");
            } else {
                /* TD-3 RAND: dizzy Smiley shuffle + sparkling LED acid scatter! */
                td3_seq_randomize(&g_seq, &g_bank, g_seq.cur_pat, g_cfg.rand_scale);
                td3_ui_expr(&g_ui, TD3_EXPR_DIZZY, 450u, now);
                td3_ui_led_fx(&g_ui, TD3_LED_FX_RAND, 420u, now);
                app_say("RAND ACID", td3_scale_name(g_cfg.rand_scale));
            }
            g_ui.dirty_mask = 3u;
        } else if (k == B_SAVE) {
            if (g_ui.view == TD3_VIEW_SIMON) {
                simon_save_to_pattern(now);
            } else if (shift) {
                /* SEL + SAVE: Replay the animated TD-3-AM Acid Wake-Up splash! */
                start_boot_anim(now);
            } else {
                save_all();
                g_ui.dirty_mask = 3u;
            }
        } else if (k == B_OCTDN || k == B_OCTUP) {
            if (g_ui.view == TD3_VIEW_SIMON) continue;
            int32_t dir = (k == B_OCTUP) ? 1 : -1;
            char tb[12];
            if (shift) {
                g_cfg.transpose = (int8_t)clamp((int32_t)g_cfg.transpose + dir, -12, 12);
                g_seq.dirty = 1u;
                td_int(g_cfg.transpose, tb);
                app_say("TRANSPOSE", tb);
            } else if (g_ui.view == TD3_VIEW_SEQ) {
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
    if ((e = plat_enc(EN_SELECT)) != 0) {
        g_ui.last_input_ms = now;
        if (g_ui.view == TD3_VIEW_SEQ) {
            int32_t ns = ((int32_t)g_seq.edit_step + e) % (int32_t)pat_len;
            if (ns < 0) ns += (int32_t)pat_len;
            g_seq.edit_step = (uint8_t)ns;
        } else if (g_ui.view == TD3_VIEW_GLO) {
            g_ui.glo_cursor = (uint8_t)clamp((int32_t)g_ui.glo_cursor + (e > 0 ? 1 : -1), 0, (int32_t)GLO_NITEMS - 1);
        } else if (g_ui.view != TD3_VIEW_SIMON) {
            int32_t np = ((int32_t)g_cfg.pattern + e) % (int32_t)TD3_NUM_PATTERNS;
            if (np < 0) np += (int32_t)TD3_NUM_PATTERNS;
            char pb[12];
            td3_seq_select_pattern(&g_seq, &g_cfg, (uint8_t)np);
            td3_pat_label((uint8_t)np, pb);
            app_say("PATTERN", pb);
        }
        g_ui.dirty_mask = 3u;
    }

    if ((e = plat_enc(EN_PRESET)) != 0) {
        g_ui.last_input_ms = now;
        if (shift) {
            g_cfg.tune = (int16_t)clamp((int32_t)g_cfg.tune + e * 10, -1200, 1200);
            touch_knob(5, "TUNE", g_cfg.tune, "C", (uint16_t)((g_cfg.tune + 1200) * 1000 / 2400));
        } else {
            g_cfg.bpm_x10 = step_u16(g_cfg.bpm_x10, e * 10, 400u, 2400u);
            touch_knob(6, "TEMPO", (int32_t)(g_cfg.bpm_x10 / 10u), " BPM",
                       (uint16_t)((g_cfg.bpm_x10 - 400u) * 1000u / 2000u));
        }
    }

    if ((e = plat_enc(EN_ALGO)) != 0) {
        g_ui.last_input_ms = now;
        if (g_ui.view == TD3_VIEW_SEQ) {
            int32_t ns = ((int32_t)g_seq.edit_step + e) % (int32_t)pat_len;
            if (ns < 0) ns += (int32_t)pat_len;
            g_seq.edit_step = (uint8_t)ns;
            g_ui.dirty_mask = 3u;
        } else {
            g_cfg.accent = step_u16(g_cfg.accent, e * 20, 0u, 1000u);
            touch_knob(4, "ACCENT", (int32_t)(g_cfg.accent / 10u), "%", g_cfg.accent);
        }
    }

    if (g_ui.view == TD3_VIEW_MAIN || g_ui.view == TD3_VIEW_RAVE || g_ui.view == TD3_VIEW_SIMON) {
        if ((e = plat_enc(EN_K1)) != 0) {
            g_cfg.cutoff = step_u16(g_cfg.cutoff, e * 20, 0u, 1000u);
            touch_knob(0, "CUTOFF", (int32_t)(g_cfg.cutoff / 10u), "%", g_cfg.cutoff);
        }
        if ((e = plat_enc(EN_K2)) != 0) {
            g_cfg.resonance = step_u16(g_cfg.resonance, e * 20, 0u, 1000u);
            touch_knob(1, "RESONANCE", (int32_t)(g_cfg.resonance / 10u), "%", g_cfg.resonance);
        }
        if ((e = plat_enc(EN_K3)) != 0) {
            g_cfg.env_mod = step_u16(g_cfg.env_mod, e * 20, 0u, 1000u);
            touch_knob(2, "ENV MOD", (int32_t)(g_cfg.env_mod / 10u), "%", g_cfg.env_mod);
        }
        if ((e = plat_enc(EN_K4)) != 0) {
            g_cfg.decay = step_u16(g_cfg.decay, e * 20, 0u, 1000u);
            touch_knob(3, "DECAY", (int32_t)(g_cfg.decay / 10u), "%", g_cfg.decay);
        }
    } else if (g_ui.view == TD3_VIEW_DIST) {
        if ((e = plat_enc(EN_K1)) != 0) {
            g_cfg.dist_drive = step_u16(g_cfg.dist_drive, e * 20, 0u, 1000u);
            touch_knob(0, "DISTORTION", (int32_t)(g_cfg.dist_drive / 10u), "%", g_cfg.dist_drive);
        }
        if ((e = plat_enc(EN_K2)) != 0) {
            g_cfg.dist_tone = step_u16(g_cfg.dist_tone, e * 20, 0u, 1000u);
            touch_knob(1, "TONE", (int32_t)(g_cfg.dist_tone / 10u), "%", g_cfg.dist_tone);
        }
        if ((e = plat_enc(EN_K3)) != 0) {
            g_cfg.dist_level = step_u16(g_cfg.dist_level, e * 20, 0u, 1000u);
            touch_knob(2, "LEVEL", (int32_t)(g_cfg.dist_level / 10u), "%", g_cfg.dist_level);
        }
        if ((e = plat_enc(EN_K4)) != 0) {
            g_cfg.mod_sub = (uint8_t)clamp((int32_t)g_cfg.mod_sub + (e > 0 ? 1 : -1), 0, 3);
            touch_knob(3, "SUB OSC", g_cfg.mod_sub, "", (uint16_t)(g_cfg.mod_sub * 333u));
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
            uint8_t cur = (st->flags & TD3_SF_REST) ? 2u : ((st->flags & TD3_SF_TIE) ? 1u : 0u);
            uint8_t nxt = (uint8_t)((cur + (e > 0 ? 1u : 2u)) % 3u);
            st->flags &= (uint8_t)~(TD3_SF_REST | TD3_SF_TIE);
            if (nxt == 1u) st->flags |= TD3_SF_TIE;
            if (nxt == 2u) st->flags |= TD3_SF_REST;
            g_seq.dirty = 1u;
            g_ui.dirty_mask = 3u;
        }
        if ((e = plat_enc(EN_K4)) != 0) {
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

/* ------------------------------------------- 3-Tier Hardware LED Choreography --- */
static void update_leds(uint32_t now_ms)
{
    static const uint8_t WK[16] = PLAT_WHITE_KEYS;
    static const uint8_t BK[11] = PLAT_BLACK_KEYS;
    uint32_t b_lit = 0u, b_mid = 0u, b_dim = 0u;
    uint32_t k_lit = g_prev_keys, k_mid = 0u, k_dim = 0u;
    const td3_pattern_t *pat = &g_bank.patterns[g_seq.cur_pat % TD3_NUM_PATTERNS];
    uint8_t len = pat->length ? pat->length : 16u;

    /* 1. Animated Power-On Wake-Up LED Comet Sweep across all 27 keys & 14 buttons! */
    if (g_ui.boot_until && now_ms < g_ui.boot_until) {
        uint32_t t = now_ms - g_ui.boot_start_ms;
        if (t < 820u) {
            int32_t pos = (int32_t)(t * 28u / 820u);
            for (int32_t i = 0; i < (int32_t)NKEYS; i++) {
                int32_t dist = pos - i;
                if (dist == 0 || dist == 1) k_lit |= 1u << (uint32_t)i;
                else if (dist >= 2 && dist <= 4) k_mid |= 1u << (uint32_t)i;
                else if (dist > 4 && dist <= 9) k_dim |= 1u << (uint32_t)i;
            }
            b_dim = (1u << NB) - 1u;
            if (t > 320u) b_lit |= LED_PLAY_GREEN;
        } else {
            /* Finale ripple across panel buttons + bright all-white salute! */
            int32_t bpos = (int32_t)((t - 820u) * NB / 480u);
            for (int32_t i = 0; i < (int32_t)NB; i++) {
                int32_t d = bpos - i;
                if (d >= 0 && d <= 2) b_lit |= 1u << (uint32_t)i;
                else b_dim |= 1u << (uint32_t)i;
            }
            for (uint32_t s = 0; s < 16u; s++) k_mid |= 1u << WK[s];
        }
        plat_lights(b_lit, k_lit, b_dim, k_dim, 1);
        plat_lights_mid(b_mid, k_mid);
        return;
    }

    /* 2. Acid Simon 303 Game LED Mode! */
    if (g_ui.view == TD3_VIEW_SIMON) {
        b_lit |= (1u << B_GLO) | (g_ui.simon_state == TD3_SIMON_PLAY ? LED_PLAY_GREEN : (1u << B_PLAY));
        if (g_ui.simon_state == TD3_SIMON_WIN) {
            uint32_t phase = (now_ms / 55u) % NKEYS;
            for (uint32_t i = 0; i < NKEYS; i++) {
                uint32_t d = (i + NKEYS - phase) % NKEYS;
                if (d < 3u) k_lit |= 1u << i;
                else if (d < 7u) k_mid |= 1u << i;
            }
        } else {
            for (uint32_t wi = 0; wi < 8u; wi++) {
                uint32_t bit = 1u << WK[wi];
                if (g_ui.simon_lit == wi)
                    k_lit |= bit;
                else if (g_ui.simon_state == TD3_SIMON_PLAY)
                    k_dim |= bit;
            }
        }
        b_dim = ((1u << NB) - 1u) & ~b_lit;
        plat_lights(b_lit, k_lit, b_dim, k_dim, 1);
        plat_lights_mid(b_mid, k_mid);
        return;
    }

    /* 3. Standard & Rave Mode Panel Button LEDs */
    if (g_ui.view == TD3_VIEW_MAIN || g_ui.view == TD3_VIEW_RAVE) b_lit |= 1u << B_HOME;
    if (g_ui.view == TD3_VIEW_DIST) b_lit |= 1u << B_FX;
    if (g_ui.view == TD3_VIEW_SEQ)  b_lit |= 1u << B_SEQ;
    if (g_ui.view == TD3_VIEW_GLO)  b_lit |= 1u << B_GLO;

    if (g_cfg.dist_on)  b_lit |= 1u << B_ENV;
    if (g_cfg.waveform) b_lit |= 1u << B_EDIT;
    if (g_seq.chain_ab) b_lit |= 1u << B_LFO;
    if (g_seq.live_rec_armed || g_seq.mode == TD3_MODE_PITCH_WR)
        b_lit |= 1u << B_REC;
    if (g_seq.dirty || now_ms < g_save_flash_until)
        b_lit |= 1u << B_SAVE;

    if (g_seq.playing) {
        if ((g_seq.bar_led && g_seq.beat_led > 2u) || g_ui.riser_active)
            b_lit |= 1u << B_PLAY;               /* Red downbeat / riser flash */
        else
            b_lit |= LED_PLAY_GREEN;             /* Solid acid green playhead */
    }

    /* 4. 16 White Keys: Comet-Tail 16-Step Sequencer LED Chase! */
    for (uint32_t s = 0; s < len && s < 16u; s++) {
        uint32_t bit = 1u << WK[s];
        int is_acc = (pat->steps[s].flags & TD3_SF_ACCENT) != 0u;
        int is_rest = (pat->steps[s].flags & TD3_SF_REST) != 0u;
        if (g_seq.playing && g_seq.cur_step == s) {
            k_lit |= bit;
        } else if (g_seq.playing && g_prev_play_step == s) {
            k_mid |= bit;                        /* Silky comet trail behind playhead! */
        } else if (g_ui.view == TD3_VIEW_SEQ && g_seq.edit_step == s) {
            k_lit |= bit;
        } else if (!is_rest) {
            if (is_acc && !g_seq.playing)
                k_mid |= bit;                    /* Accented steps shine medium bright! */
            else
                k_dim |= bit;
        }
    }

    /* 5. 11 Black Keys: Tactile Knob Value Gauge OR Live VCF Acid Envelope VU Meter! */
    if (now_ms < g_ui.knob_bar_until) {
        uint32_t segs = ((uint32_t)g_ui.knob_bar_val * 11u + 500u) / 1000u;
        for (uint32_t i = 0; i < 11u; i++) {
            uint32_t bit = 1u << BK[i];
            if (i + 1u == segs) k_lit |= bit;
            else if (i < segs)  k_mid |= bit;
        }
    } else if (g_seq.playing || g_meter.gate_active) {
        float vu = g_meter.env_level * 0.72f + g_meter.accent_charge * 0.38f + (float)g_ui.aftertouch * 0.004f;
        int32_t segs = (int32_t)(vu * 11.0f);
        if (segs > 11) segs = 11;
        for (int32_t i = 0; i < segs; i++) {
            uint32_t bit = 1u << BK[i];
            if (i == segs - 1 && (g_meter.accent_active || g_meter.clip_flash))
                k_lit |= bit;
            else
                k_mid |= bit;
        }
    }

    /* 6. Live Acid Drop Riser accelerating sweep across ALL 27 keys! */
    if (g_ui.riser_active) {
        uint32_t lit_n = (uint32_t)g_ui.riser_pct * NKEYS / 100u;
        for (uint32_t i = 0; i < NKEYS; i++) {
            if (i < lit_n) k_lit |= 1u << i;
            else if (i < lit_n + 3u) k_mid |= 1u << i;
        }
    }

    /* 7. Transient Micro-Interaction LED FX Overlays! */
    if (g_ui.fx_led_mode != TD3_LED_FX_NONE && now_ms < g_ui.fx_led_until) {
        uint32_t dt = now_ms - g_ui.fx_led_start;
        uint32_t dur = g_ui.fx_led_until - g_ui.fx_led_start;
        if (dur == 0u) dur = 1u;
        if (g_ui.fx_led_mode == TD3_LED_FX_RAND) {
            /* Sparkling acid random scatter across keys */
            uint32_t h = (now_ms / 40u) * 2654435761u;
            uint32_t mask = (1u << 0) | (1u << 8) | (1u << 16);
            k_lit |= (h & 0x07FFFFFFu) & ((h >> 5) | mask);
        } else if (g_ui.fx_led_mode == TD3_LED_FX_SAVE) {
            /* Center-outward golden wave across all 27 keys */
            int32_t rad = (int32_t)(dt * 15u / dur);
            for (int32_t i = 0; i < (int32_t)NKEYS; i++) {
                int32_t d = i > 13 ? i - 13 : 13 - i;
                if (d == rad || d == rad - 1) k_lit |= 1u << (uint32_t)i;
                else if (d < rad) k_mid |= 1u << (uint32_t)i;
            }
        } else if (g_ui.fx_led_mode == TD3_LED_FX_DIST) {
            /* Punchy button shockwave */
            if (((dt / 65u) & 1u) == 0u)
                b_lit |= (1u << B_FX) | (1u << B_ENV) | (1u << B_SEL);
        } else if (g_ui.fx_led_mode == TD3_LED_FX_DROP) {
            /* Instant all-keys acid drop flash! */
            if (dt < 120u) {
                k_lit = (1u << NKEYS) - 1u;
                b_lit = (1u << NB) - 1u;
            }
        } else if (g_ui.fx_led_mode == TD3_LED_FX_WIN) {
            /* Celebration wave across all 27 keys! */
            uint32_t pos = (dt * NKEYS) / dur;
            for (uint32_t i = 0; i < NKEYS; i++) {
                int32_t d = (int32_t)pos - (int32_t)i;
                if (d >= 0 && d <= 2) k_lit |= 1u << i;
                else if (d > 2 && d <= 5) k_mid |= 1u << i;
            }
        }
    } else {
        g_ui.fx_led_mode = TD3_LED_FX_NONE;
    }

    b_dim = ((1u << NB) - 1u) & ~b_lit & ~b_mid;
    k_mid &= ~k_lit;
    k_dim &= ~(k_lit | k_mid);
    plat_lights(b_lit, k_lit, b_dim, k_dim, 1);
    plat_lights_mid(b_mid, k_mid);
}

/* ----------------------------------------------------- Main UI Loop (~60 Hz) --- */
void app_ui_init(void)
{
    uint32_t now = plat_ms();
    touch_on(1);
    lcd_fill(0, 0, 240, 240, C_TD_BG);
    g_ui.last_input_ms = now;
    g_ui.next_blink_ms = now + 3500u;
    g_ui.wave_anim = g_cfg.waveform ? 8u : 0u;
    g_ui.dist_anim = g_cfg.dist_on ? 8u : 0u;
#ifndef PLAT_HOST
    /* On real FM-1 hardware (and interactive fm1-live / browser emu), play the snappy 303 Acid Wake-Up! */
    start_boot_anim(now);
#endif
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
    static uint32_t last_anim_ms = 0u;
    uint32_t now = plat_ms();

    handle_input();

    /* 1. Animated Boot Wake-Up Chime & Frame Pacing */
    if (g_ui.boot_until) {
        if (now >= g_ui.boot_until) {
            g_ui.boot_until = 0u;
            td3_dsp_note_off(&g_dsp);
            g_ui.dirty_mask = 3u;
        } else {
            uint32_t t = now - g_ui.boot_start_ms;
            /* Signature 3-note 303 acid wake-up chime (respects MASTER knob!) */
            if (g_ui.boot_step == 0u && t >= 180u) {
                g_ui.boot_step = 1u;
                td3_dsp_note_on(&g_dsp, 36, 0u, 0u);
            } else if (g_ui.boot_step == 1u && t >= 340u) {
                g_ui.boot_step = 2u;
                td3_dsp_note_on(&g_dsp, 48, 0u, 1u);
            } else if (g_ui.boot_step == 2u && t >= 520u) {
                g_ui.boot_step = 3u;
                td3_dsp_note_on(&g_dsp, 43, 1u, 0u);
            } else if (g_ui.boot_step == 3u && t >= 760u) {
                g_ui.boot_step = 4u;
                td3_dsp_note_off(&g_dsp);
            }
            if (now - last_anim_ms >= 32u) {
                last_anim_ms = now;
                g_ui.dirty_mask = 3u;
            }
            update_leds(now);
            td3_ui_draw(&g_ui, &g_cfg, &g_bank, &g_seq, &g_meter, now);
            return;
        }
    }

    /* 2. Acid Simon 303 Mini-Game Sequencer Tick */
    simon_tick(now);

    /* 3. Smooth Slide Switch Mechanical Travel (0..8) */
    {
        uint8_t wt = g_cfg.waveform ? 8u : 0u;
        uint8_t dt = g_cfg.dist_on ? 8u : 0u;
        if (g_ui.wave_anim != wt) {
            g_ui.wave_anim = (g_ui.wave_anim < wt)
                ? (uint8_t)(g_ui.wave_anim + 2u > wt ? wt : g_ui.wave_anim + 2u)
                : (uint8_t)(g_ui.wave_anim < 2u ? 0u : g_ui.wave_anim - 2u);
            if (g_ui.view == TD3_VIEW_MAIN) g_ui.dirty_mask |= 2u;
        }
        if (g_ui.dist_anim != dt) {
            g_ui.dist_anim = (g_ui.dist_anim < dt)
                ? (uint8_t)(g_ui.dist_anim + 2u > dt ? dt : g_ui.dist_anim + 2u)
                : (uint8_t)(g_ui.dist_anim < 2u ? 0u : g_ui.dist_anim - 2u);
            if (g_ui.view == TD3_VIEW_MAIN) g_ui.dirty_mask |= 2u;
            if (g_ui.view == TD3_VIEW_DIST) g_ui.dirty_mask |= 1u;
        }
    }

    /* 4. Living Acid Smiley Smooth Eye Gaze + Natural Blinking! */
    if (g_ui.gaze_until && now >= g_ui.gaze_until) {
        g_ui.eye_tx = 0;
        g_ui.eye_ty = 0;
        g_ui.gaze_until = 0u;
    }
    if (g_ui.eye_x != g_ui.eye_tx || g_ui.eye_y != g_ui.eye_ty) {
        int32_t dx = (int32_t)g_ui.eye_tx - (int32_t)g_ui.eye_x;
        int32_t dy = (int32_t)g_ui.eye_ty - (int32_t)g_ui.eye_y;
        g_ui.eye_x += (int16_t)(dx / 3 + (dx > 0 ? 1 : (dx < 0 ? -1 : 0)));
        g_ui.eye_y += (int16_t)(dy / 3 + (dy > 0 ? 1 : (dy < 0 ? -1 : 0)));
        if (dx > -3 && dx < 3) g_ui.eye_x = g_ui.eye_tx;
        if (dy > -3 && dy < 3) g_ui.eye_y = g_ui.eye_ty;
        if (g_ui.view == TD3_VIEW_MAIN) g_ui.dirty_mask |= 2u;
        if (g_ui.view == TD3_VIEW_RAVE || g_ui.view == TD3_VIEW_SIMON) g_ui.dirty_mask |= 1u;
    }
    if (now >= g_ui.next_blink_ms) {
        g_ui.blink_until = now + 115u;
        g_ui.next_blink_ms = now + 3400u + (rng_next(&g_seq) % 2800u);
        if (g_ui.view == TD3_VIEW_MAIN) g_ui.dirty_mask |= 2u;
        if (g_ui.view == TD3_VIEW_RAVE || g_ui.view == TD3_VIEW_SIMON) g_ui.dirty_mask |= 1u;
    }
    if (g_ui.blink_until && now >= g_ui.blink_until) {
        g_ui.blink_until = 0u;
        if (g_ui.view == TD3_VIEW_MAIN) g_ui.dirty_mask |= 2u;
        if (g_ui.view == TD3_VIEW_RAVE || g_ui.view == TD3_VIEW_SIMON) g_ui.dirty_mask |= 1u;
    }
    if (g_ui.expr_until && now >= g_ui.expr_until) {
        g_ui.expr_until = 0u;
        g_ui.expr_override = TD3_EXPR_AUTO;
        g_ui.dirty_mask = 3u;
    }
    if (g_ui.spark_until && now >= g_ui.spark_until) {
        g_ui.spark_until = 0u;
        g_ui.dirty_mask = 3u;
    }

    /* 5. Decay tempo beat LED smoothly at ~60 Hz */
    if (g_seq.beat_led > 0u) {
        g_seq.beat_led--;
        if (g_seq.beat_led == 0u)
            g_ui.dirty_mask |= (g_ui.view == TD3_VIEW_RAVE ? 3u : 1u);
    }

    /* 6. Smart dirty-region redraw triggers */
    if (g_seq.cur_step != last_step || g_seq.cur_pat != last_pat) {
        g_prev_play_step = last_step;
        last_step = g_seq.cur_step;
        last_pat  = g_seq.cur_pat;
        g_ui.dirty_mask = 3u;
    }
    if (g_meter.current_note != last_note || g_seq.beat_led != last_beat) {
        last_note = g_meter.current_note;
        last_beat = g_seq.beat_led;
        g_ui.dirty_mask |= 1u;
        if (g_ui.view == TD3_VIEW_MAIN || g_ui.view == TD3_VIEW_RAVE)
            g_ui.dirty_mask |= 2u;
    }
    /* Smooth ~25 fps Smiley mouth/hypno/sleepy animation & Rave scope updates when active! */
    if (now - last_anim_ms >= 40u) {
        int animated = g_seq.playing || g_meter.gate_active || g_ui.riser_active ||
                       (now > g_ui.last_input_ms + 25000u);
        if (animated && (g_ui.view == TD3_VIEW_MAIN || g_ui.view == TD3_VIEW_RAVE)) {
            last_anim_ms = now;
            g_ui.dirty_mask |= (g_ui.view == TD3_VIEW_RAVE ? 3u : 2u);
        }
    }
    if ((g_ui.view == TD3_VIEW_DIST || g_ui.view == TD3_VIEW_RAVE) &&
        g_meter.scope_seq != g_ui.last_scope_seq) {
        g_ui.last_scope_seq = g_meter.scope_seq;
        g_ui.dirty_mask |= 2u;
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

    /* 7. Screen reader heartbeat */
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
    else if (!strcmp(what, "shades"))   *got = g_ui.shades_on;
    else if (!strcmp(what, "simon_state")) *got = g_ui.simon_state;
    else if (!strcmp(what, "simon_len"))   *got = g_ui.simon_len;
    else if (!strcmp(what, "simon_score")) *got = g_ui.simon_score;
    else if (!strcmp(what, "aftertouch"))  *got = g_ui.aftertouch;
    else return 0;
    return 1;
}
#endif
