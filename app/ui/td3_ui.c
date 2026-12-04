/* SPDX-License-Identifier: MPL-2.0
 * Behringer TD-3-AM (Yellow Acid Edition) Authentic 240x240 UI Renderer.
 * Features the living sound-reactive Acid Smiley, full-screen Rave Visualizer,
 * animated boot wake-up, and playable Acid Simon 303 light-up memory game.
 * Included by app.c after fm1-base's gfx.c (cv_begin, cv_rect, cv_line, cv_pset, cv_text, FONT_*). */
#include "td3_ui.h"

/* ================= Authentic Behringer TD-3-AM Color Palette (RGB565) ================= */
#define C_TD_BG        RGB(250, 184,  10)   /* Signature Behringer TD-3-AM Acid Yellow chassis */
#define C_TD_BG_DARK   RGB(222, 154,   6)   /* Recessed yellow panel shadow / bevel */
#define C_TD_BG_HI     RGB(255, 214,  68)   /* Subtle warm highlight */
#define C_TD_INK       RGB( 20,  20,  22)   /* Crisp jet-black silkscreen ink & borders */
#define C_TD_CHAR      RGB( 32,  32,  36)   /* Dark charcoal callout bars (PITCH MODE / TIME MODE) */
#define C_TD_CHAR2     RGB( 50,  50,  56)   /* Charcoal secondary surface */
#define C_TD_SILV_DK   RGB( 58,  56,  52)   /* Knob serrated dark rubber skirt */
#define C_TD_SILV_MID  RGB(142, 146, 152)   /* Knob brushed aluminum shadow */
#define C_TD_SILV      RGB(196, 200, 204)   /* Silver metallic cap / tactile step button */
#define C_TD_SILV_HI   RGB(240, 242, 246)   /* Specular metallic highlight */
#define C_TD_LED_ON    RGB(255,  36,  28)   /* Bright scarlet red hardware LED */
#define C_TD_LED_CORE  RGB(255, 192, 172)   /* Glowing LED hot center */
#define C_TD_LED_OFF   RGB(122,  76,  34)   /* Unlit LED lens on yellow panel */
#define C_TD_LED_GRN   RGB( 46, 224,  76)   /* Active sync / play green indicator */
#define C_TD_ACC_ORG   RGB(224,  68,  10)   /* Accent indicator blaze */
#define C_TD_SCOPE_BG  RGB( 18,  18,  20)   /* Oscilloscope screen background */
#define C_TD_SCOPE_GRD RGB( 46,  42,  26)   /* Oscilloscope subtle grid */

/* Integer formatting helpers (no printf/libc bloat) */
static void td_cat(char *dst, const char *src)
{
    while (*dst) dst++;
    while (*src) *dst++ = *src++;
    *dst = 0;
}

static void td_int(int32_t v, char *out)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do { t[n++] = (char)('0' + u % 10u); u /= 10u; } while (u && n < 11);
    if (v < 0) *out++ = '-';
    while (n) *out++ = t[--n];
    *out = 0;
}

static void td_note(int32_t note, char *out)
{
    static const char *const NM[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    char ob[8];
    if (note < 0) { out[0] = '-'; out[1] = '-'; out[2] = 0; return; }
    out[0] = 0;
    td_cat(out, NM[note % 12]);
    td_int(note / 12 - 1, ob);
    td_cat(out, ob);
}

/* ================= Vector Graphics Primitives on cv_px ================= */
static void td_hline(int32_t x, int32_t y, int32_t w, uint16_t c)
{
    if (w > 0) cv_rect(x, y, w, 1, c);
}

static void td_vline(int32_t x, int32_t y, int32_t h, uint16_t c)
{
    if (h > 0) cv_rect(x, y, 1, h, c);
}

static void td_frame(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    td_hline(x, y, w, c);
    td_hline(x, y + h - 1, w, c);
    td_vline(x, y, h, c);
    td_vline(x + w - 1, y, h, c);
}

/* Filled circle (integer midpoint scanlines - super fast!) */
static void td_fill_circle(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t dy;
    int32_t r2 = r * r;
    if (r <= 0) return;
    for (dy = -r; dy <= r; dy++) {
        int32_t dx = 0;
        while ((dx + 1) * (dx + 1) + dy * dy <= r2)
            dx++;
        cv_rect(cx - dx, cy + dy, dx * 2 + 1, 1, c);
    }
}

/* Crisp ring (outer radius r_out, inner radius r_in) */
static void td_ring(int32_t cx, int32_t cy, int32_t r_out, int32_t r_in, uint16_t c)
{
    int32_t dx, dy;
    int32_t ro2 = r_out * r_out;
    int32_t ri2 = r_in > 0 ? r_in * r_in : 0;
    if (r_out <= 0) return;
    for (dy = -r_out; dy <= r_out; dy++) {
        int32_t py = cy + dy;
        if (py < 0 || py >= 120) continue; /* Band-aware fast clip! */
        for (dx = -r_out; dx <= r_out; dx++) {
            int32_t d2 = dx * dx + dy * dy;
            if (d2 <= ro2 && d2 >= ri2)
                cv_pset(cx + dx, py, c);
        }
    }
}

/* Thick line (2px or 3px crisp pointer / smile stroke) */
static void td_thick_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)
{
    cv_line(x0, y0, x1, y1, c);
    cv_line(x0 + 1, y0, x1 + 1, y1, c);
    cv_line(x0, y0 + 1, x1, y1 + 1, c);
}

static void td_bold_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t w, uint16_t c)
{
    if (w <= 2) {
        td_thick_line(x0, y0, x1, y1, c);
        return;
    }
    int32_t o;
    for (o = -1; o <= 1; o++) {
        cv_line(x0 + o, y0, x1 + o, y1, c);
        cv_line(x0, y0 + o, x1, y1 + o, c);
    }
}

/* Filled rounded vertical capsule (for iconic Acid Smiley eyes!) */
static void td_capsule(int32_t cx, int32_t cy, int32_t w, int32_t h, uint16_t c)
{
    if (w < 2) w = 2;
    if (h < 3) h = 3;
    int32_t x0 = cx - w / 2;
    int32_t y0 = cy - h / 2;
    if (w >= 6 && h >= 8) {
        cv_rect(x0 + 2, y0,     w - 4, h,     c);
        cv_rect(x0 + 1, y0 + 1, w - 2, h - 2, c);
        cv_rect(x0,     y0 + 2, w,     h - 4, c);
    } else {
        cv_rect(x0,     y0 + 1, w,     h - 2, c);
        cv_rect(x0 + 1, y0,     w - 2, h,     c);
    }
}

/* Centered text inside [x, x+w) */
static void td_text_cx(int32_t x, int32_t y, int32_t w, const felucca_font_t *f, const char *s, uint16_t c)
{
    int32_t tw = text_w(f, s);
    cv_text(x + (w - tw) / 2, y, f, s, c);
}

/* Authentic TD-3 dark charcoal pill bar with Acid Yellow text */
static void td_bar(int32_t x, int32_t y, int32_t w, int32_t h, const char *label, uint16_t bg, uint16_t fg)
{
    cv_rect(x + 1, y, w - 2, h, bg);
    cv_rect(x, y + 1, w, h - 2, bg);
    if (label && label[0])
        td_text_cx(x, y + (h - FONT_T.h) / 2, w, &FONT_T, label, fg);
}

/* Authentic TD-3 Hardware Red LED (lit with glowing hot core, or unlit dark amber-brown lens) */
static void td_led(int32_t cx, int32_t cy, int32_t r, int on, uint16_t on_col)
{
    td_fill_circle(cx, cy, r + 1, C_TD_INK);
    if (on) {
        td_fill_circle(cx, cy, r, on_col);
        if (r >= 2)
            cv_pset(cx - 1, cy - 1, on_col == C_TD_LED_ON ? C_TD_LED_CORE : C_WHITE);
    } else {
        td_fill_circle(cx, cy, r, C_TD_LED_OFF);
        if (r >= 2)
            cv_pset(cx - 1, cy - 1, C_TD_BG_DARK);
    }
}

/* ================= Iconic Behringer TD-3 Geometric Logo ================= */
static void td_draw_logo(int32_t x, int32_t y, int32_t sc)
{
    /* 'T' */
    cv_rect(x, y, 11 * sc, 2 * sc, C_TD_INK);
    cv_rect(x + 4 * sc, y + 2 * sc, 3 * sc, 8 * sc, C_TD_INK);

    /* 'D' */
    int32_t dx = x + 13 * sc;
    cv_rect(dx, y, 9 * sc, 2 * sc, C_TD_INK);
    cv_rect(dx, y + 8 * sc, 9 * sc, 2 * sc, C_TD_INK);
    cv_rect(dx, y, 3 * sc, 10 * sc, C_TD_INK);
    cv_rect(dx + 8 * sc, y + 2 * sc, 3 * sc, 6 * sc, C_TD_INK);

    /* '-' */
    int32_t mx = dx + 13 * sc;
    cv_rect(mx, y + 4 * sc, 5 * sc, 2 * sc, C_TD_INK);

    /* '3' */
    int32_t tx = mx + 7 * sc;
    cv_rect(tx, y, 10 * sc, 2 * sc, C_TD_INK);
    cv_rect(tx + 2 * sc, y + 4 * sc, 8 * sc, 2 * sc, C_TD_INK);
    cv_rect(tx, y + 8 * sc, 10 * sc, 2 * sc, C_TD_INK);
    cv_rect(tx + 8 * sc, y + 1 * sc, 3 * sc, 8 * sc, C_TD_INK);
}

/* Precomputed 16-angle unit circle (sin, cos * 256) for radial sunbursts, hypno eyes & sparks! */
static const int16_t SIN16[16] = {
       0,   98,  181,  237,  256,  237,  181,   98,
       0,  -98, -181, -237, -256, -237, -181,  -98
};
static const int16_t COS16[16] = {
     256,  237,  181,   98,    0,  -98, -181, -237,
    -256, -237, -181,  -98,    0,   98,  181,  237
};

/* ================= LIVING, SOUND-REACTIVE ACID SMILEY ENGINE ================= */
/* Renders the iconic Behringer TD-3-AM Acid Smiley at ANY scale (r = 16..76) and safely clips
 * across 240x120 canvas bands! Reacts organically to gaze, blinking, sleepiness, accents,
 * live VCF filter envelope, legato slides, high resonance, DS-1 distortion, aftertouch,
 * Acid Drop riser, and the hidden 1988 Acid Rave Sunglasses Easter egg! */
static void td_draw_smiley_live(int32_t cx, int32_t cy, int32_t r,
                                const td3_ui_t *u, const td3_settings_t *cfg,
                                const td3_seq_t *seq, const td3_meter_t *meter,
                                uint32_t now_ms, int fill_bg, int allow_sparks)
{
    int32_t dx, dy;
    int32_t thick = r >= 55 ? 5 : (r >= 26 ? 3 : 2);
    uint8_t expr = (u && now_ms < u->expr_until) ? u->expr_override : TD3_EXPR_AUTO;
    int blinking = (u && now_ms < u->blink_until && expr == TD3_EXPR_AUTO);
    int playing  = (seq && seq->playing);
    int dist_on  = (cfg && cfg->dist_on);
    int clip     = (meter && meter->clip_flash);
    int accent   = (meter && meter->accent_active && meter->vca_level > 0.12f);
    int sliding  = (meter && meter->slide_active && meter->gate_active);
    int meltdown = (cfg && dist_on && cfg->cutoff >= 940u && cfg->resonance >= 940u &&
                    (playing || (meter && meter->gate_active)));
    int demon    = (dist_on && (clip || (cfg && cfg->dist_drive >= 800u && meter && meter->vca_level > 0.25f) || meltdown));
    int hypno    = (cfg && cfg->resonance >= 860u && (playing || (meter && meter->gate_active)) && !demon);
    int sleepy   = (u && !playing && !(meter && meter->gate_active) && expr == TD3_EXPR_AUTO &&
                    now_ms > u->last_input_ms + 25000u && u->view != TD3_VIEW_SIMON);
    int shades   = (u && u->shades_on);
    int riser    = (u && u->riser_active);

    /* Organic micro-motion: beat bob + distortion bass rumble! */
    if (seq && seq->beat_led > 2u && r >= 18)
        cy -= (r >= 50 ? 2 : 1);
    if (demon && clip)
        cx += ((now_ms >> 4) & 1u) ? 1 : -1;

    /* Radial comic Acid Sparks around perimeter on hard hits / drops / meltdown! */
    if (allow_sparks && u && (now_ms < u->spark_until || meltdown || (accent && r >= 48))) {
        uint16_t scol = (demon || meltdown) ? C_TD_LED_ON : C_TD_INK;
        int32_t r0 = r + 2;
        int32_t r1 = r + (r >= 50 ? 11 : 4);
        uint32_t phase = ((now_ms / 90u) & 1u);
        for (int s = 0; s < 8; s++) {
            uint32_t ai = (uint32_t)((s * 2 + (int)phase) & 15);
            int32_t sx0 = cx + (SIN16[ai] * r0) / 256;
            int32_t sy0 = cy - (COS16[ai] * r0) / 256;
            int32_t sx1 = cx + (SIN16[ai] * r1) / 256;
            int32_t sy1 = cy - (COS16[ai] * r1) / 256;
            if (r >= 50)
                td_thick_line(sx0, sy0, sx1, sy1, scol);
            else
                cv_line(sx0, sy0, sx1, sy1, scol);
        }
    }

    /* Optional solid Acid Yellow face fill (keeps background sunburst clean in Rave mode!) */
    if (fill_bg) {
        uint16_t face_c = meltdown ? C_TD_BG_HI : C_TD_BG;
        td_fill_circle(cx, cy, r - 1, face_c);
    }

    /* Outer iconic bold black Smiley ring (glows hot red edge during Meltdown!) */
    if (meltdown)
        td_ring(cx, cy, r + 1, r, C_TD_LED_ON);
    td_ring(cx, cy, r, r - thick, C_TD_INK);

    /* Compute eye anchors + smooth gaze tracking toward touched knobs & played keys! */
    int32_t ex = r * 30 / 100;
    int32_t ey = cy - r * 21 / 100;
    int32_t gx = u ? ((int32_t)u->eye_x * (r * 13 / 100)) / 100 : 0;
    int32_t gy = u ? ((int32_t)u->eye_y * (r * 10 / 100)) / 100 : 0;
    int32_t lx = cx - ex + gx;
    int32_t rx = cx + ex + gx;
    int32_t ecy = ey + gy;

    int32_t ew = r >= 55 ? 12 : (r >= 26 ? 5 : 3);
    int32_t eh = r * 34 / 100;
    if (eh < 5) eh = 5;
    /* Widen eyes slightly under finger aftertouch pressure or accent! */
    if (u && u->aftertouch > 25u)
        ew += (r >= 50 ? 3 : 1);

    /* ---- EYES ---- */
    if (shades) {
        /* Easter Egg: Iconic 1988 Acid Rave Sunglasses (B-) with animated accent glint! */
        int32_t lw = r * 44 / 100;
        int32_t lh = r * 32 / 100;
        if (lh < 6) lh = 6;
        int32_t bridge = r * 10 / 100;
        if (bridge < 2) bridge = 2;
        int32_t sy = ecy - lh / 2;
        int32_t l0 = cx + gx - bridge / 2 - lw;
        int32_t r0 = cx + gx + bridge / 2;

        /* Top brow bar & temples */
        cv_rect(l0 - 2, sy, lw * 2 + bridge + 4, thick, C_TD_INK);
        /* Left & right chunky lenses (slightly tapered bottom corners) */
        cv_rect(l0,     sy, lw, lh - 1, C_TD_INK);
        cv_rect(l0 + 1, sy + lh - 1, lw - 2, 1, C_TD_INK);
        cv_rect(r0,     sy, lw, lh - 1, C_TD_INK);
        cv_rect(r0 + 1, sy + lh - 1, lw - 2, 1, C_TD_INK);

        /* Crisp diagonal specular glint across both lenses (flashes & sweeps on beat/accent!) */
        int32_t gshift = (accent || (seq && seq->beat_led > 3u)) ? (lw / 4) : 0;
        uint16_t glint_c = (accent || demon) ? C_WHITE : C_TD_BG_HI;
        int32_t gl = lh - 3;
        if (gl < 3) gl = 3;
        cv_line(l0 + 2 + gshift, sy + gl, l0 + 2 + gshift + gl / 2, sy + 2, glint_c);
        cv_line(r0 + 2 + gshift, sy + gl, r0 + 2 + gshift + gl / 2, sy + 2, glint_c);
        if (r >= 45) {
            cv_line(l0 + 5 + gshift, sy + gl, l0 + 5 + gshift + gl / 2, sy + 2, glint_c);
            cv_line(r0 + 5 + gshift, sy + gl, r0 + 5 + gshift + gl / 2, sy + 2, glint_c);
        }
    } else if (expr == TD3_EXPR_HAPPY) {
        /* Joyful ^  ^ arched smile eyes (SAVE / Simon WIN!) */
        int32_t aw = r * 18 / 100;
        int32_t ah = r * 13 / 100;
        if (aw < 3) aw = 3;
        if (ah < 3) ah = 3;
        td_bold_line(lx - aw, ecy + ah / 2, lx,      ecy - ah,     thick, C_TD_INK);
        td_bold_line(lx,      ecy - ah,     lx + aw, ecy + ah / 2, thick, C_TD_INK);
        td_bold_line(rx - aw, ecy + ah / 2, rx,      ecy - ah,     thick, C_TD_INK);
        td_bold_line(rx,      ecy - ah,     rx + aw, ecy + ah / 2, thick, C_TD_INK);
    } else if (expr == TD3_EXPR_DIZZY) {
        /* Dizzy X  X eyes (RAND acid shuffle / Simon FAIL!) */
        int32_t xr = r * 16 / 100;
        if (xr < 3) xr = 3;
        td_bold_line(lx - xr, ecy - xr, lx + xr, ecy + xr, thick, C_TD_INK);
        td_bold_line(lx - xr, ecy + xr, lx + xr, ecy - xr, thick, C_TD_INK);
        td_bold_line(rx - xr, ecy - xr, rx + xr, ecy + xr, thick, C_TD_INK);
        td_bold_line(rx - xr, ecy + xr, rx + xr, ecy - xr, thick, C_TD_INK);
    } else if (expr == TD3_EXPR_WINK) {
        /* Cheeky Wink: Left eye '>', Right eye bright oval! */
        int32_t ww = r * 18 / 100;
        int32_t wh = r * 12 / 100;
        if (ww < 3) ww = 3;
        if (wh < 2) wh = 2;
        td_bold_line(lx - ww, ecy - wh, lx + ww, ecy,      thick, C_TD_INK);
        td_bold_line(lx + ww, ecy,      lx - ww, ecy + wh, thick, C_TD_INK);
        td_capsule(rx, ecy, ew, eh, C_TD_INK);
        if (r >= 18)
            cv_rect(rx - 1, ecy - eh / 2 + 2, r >= 50 ? 3 : 2, r >= 50 ? 3 : 2, C_TD_BG_HI);
    } else if (expr == TD3_EXPR_SHOCK || riser) {
        /* Wide-eyed Shock / Acid Drop charge-up! */
        int32_t er = r * 17 / 100;
        if (er < 4) er = 4;
        td_ring(lx, ecy, er, er - (r >= 50 ? 3 : 2), C_TD_INK);
        td_ring(rx, ecy, er, er - (r >= 50 ? 3 : 2), C_TD_INK);
        int32_t pr = r >= 50 ? 3 : 1;
        uint16_t pc = riser ? C_TD_LED_ON : C_TD_INK;
        td_fill_circle(lx, ecy, pr, pc);
        td_fill_circle(rx, ecy, pr, pc);
    } else if (blinking) {
        /* Natural smooth blink */
        int32_t bw = r * 18 / 100;
        if (bw < 3) bw = 3;
        cv_rect(lx - bw, ecy, bw * 2 + 1, thick > 2 ? 3 : 2, C_TD_INK);
        cv_rect(rx - bw, ecy, bw * 2 + 1, thick > 2 ? 3 : 2, C_TD_INK);
    } else if (hypno) {
        /* Hypnotic spinning 303 self-oscillation eyes! */
        int32_t er = r * 17 / 100;
        if (er < 4) er = 4;
        td_ring(lx, ecy, er, er - (r >= 50 ? 3 : 2), C_TD_INK);
        td_ring(rx, ecy, er, er - (r >= 50 ? 3 : 2), C_TD_INK);
        uint32_t a1 = (now_ms / 45u) & 15u;
        uint32_t a2 = (16u - a1) & 15u;
        int32_t orad = er - (r >= 50 ? 5 : 2);
        if (orad < 1) orad = 1;
        int32_t pr = r >= 50 ? 4 : 2;
        td_fill_circle(lx + (SIN16[a1] * orad) / 256, ecy - (COS16[a1] * orad) / 256, pr, C_TD_INK);
        td_fill_circle(rx + (SIN16[a2] * orad) / 256, ecy - (COS16[a2] * orad) / 256, pr, C_TD_INK);
    } else if (sleepy) {
        /* Relaxed half-lidded sleepy chill eyes + floating "z" */
        int32_t sw = r * 18 / 100;
        if (sw < 3) sw = 3;
        td_capsule(lx, ecy + 1, ew, eh / 2, C_TD_INK);
        td_capsule(rx, ecy + 1, ew, eh / 2, C_TD_INK);
        cv_rect(lx - sw, ecy - 1, sw * 2 + 1, 2, C_TD_INK);
        cv_rect(rx - sw, ecy - 1, sw * 2 + 1, 2, C_TD_INK);
        /* Tiny animated floating 'z' top-right */
        int32_t zoff = (int32_t)((now_ms / 400u) & 3u);
        int32_t zx = cx + r - 3;
        int32_t zy = cy - r + 2 - zoff;
        td_hline(zx, zy, 5, C_TD_INK);
        cv_line(zx + 4, zy, zx, zy + 4, C_TD_INK);
        td_hline(zx, zy + 4, 5, C_TD_INK);
    } else {
        /* Classic authentic Behringer TD-3-AM vertical oval eyes! */
        int32_t cur_eh = sliding ? (eh * 72 / 100) : eh;
        td_capsule(lx, ecy, ew, cur_eh, C_TD_INK);
        td_capsule(rx, ecy, ew, cur_eh, C_TD_INK);

        /* Fiery eyebrows + glowing scarlet cores in DS-1 Acid Demon mode! */
        if (demon) {
            int32_t bw = r * 22 / 100;
            int32_t by = ecy - cur_eh / 2 - (r >= 50 ? 5 : 2);
            td_bold_line(lx - bw / 2, by - (r >= 50 ? 4 : 2), lx + bw, by + (r >= 50 ? 4 : 2), thick, C_TD_INK);
            td_bold_line(rx + bw / 2, by - (r >= 50 ? 4 : 2), rx - bw, by + (r >= 50 ? 4 : 2), thick, C_TD_INK);
            int32_t pr = r >= 50 ? 3 : 1;
            td_fill_circle(lx, ecy, pr, C_TD_LED_ON);
            td_fill_circle(rx, ecy, pr, C_TD_LED_ON);
        } else if (accent || (meter && meter->env_level > 0.55f)) {
            /* Bright sparkling acid glint in eyes! */
            int32_t gs = r >= 50 ? 3 : 1;
            cv_rect(lx - gs / 2, ecy - cur_eh / 2 + (r >= 50 ? 4 : 1), gs, gs, C_TD_BG_HI);
            cv_rect(rx - gs / 2, ecy - cur_eh / 2 + (r >= 50 ? 4 : 1), gs, gs, C_TD_BG_HI);
        }
    }

    /* ---- SOUND-REACTIVE MOUTH ---- */
    int32_t open_amt = 0;
    if (meter && meter->gate_active) {
        open_amt = (int32_t)(meter->env_level * 62.0f) + (accent ? 28 : 0);
        if (u) open_amt += ((int32_t)u->aftertouch * 36) / 127;
    }
    if (riser) open_amt = 45 + (int32_t)u->riser_pct / 2;
    if (expr == TD3_EXPR_SHOCK) open_amt = 95;
    if (open_amt > 100) open_amt = 100;

    int32_t mr = r * 62 / 100;
    int32_t m_thick = r >= 55 ? 5 : (r >= 26 ? 3 : 2);
    int32_t y_min = r * 6 / 100;

    if (expr == TD3_EXPR_DIZZY) {
        /* Wavy shocked squiggle mouth (~^~) */
        int32_t mw = r * 42 / 100;
        int32_t my = cy + r * 30 / 100;
        int32_t amp = r >= 50 ? 6 : 3;
        td_bold_line(cx - mw,     my,       cx - mw / 2, my - amp, m_thick, C_TD_INK);
        td_bold_line(cx - mw / 2, my - amp, cx,          my + amp, m_thick, C_TD_INK);
        td_bold_line(cx,          my + amp, cx + mw / 2, my - amp, m_thick, C_TD_INK);
        td_bold_line(cx + mw / 2, my - amp, cx + mw,     my,       m_thick, C_TD_INK);
    } else if (expr == TD3_EXPR_SHOCK || (riser && open_amt >= 60)) {
        /* Open surprised Acid "O" mouth! */
        int32_t orx = r * 24 / 100;
        int32_t ory = r * (22 + open_amt / 8) / 100;
        int32_t my = cy + r * 34 / 100;
        td_capsule(cx, my, orx * 2, ory * 2, C_TD_INK);
        if (orx >= 4 && ory >= 5)
            td_capsule(cx, my + 1, orx * 2 - m_thick * 2, ory * 2 - m_thick * 2,
                       demon ? C_TD_LED_ON : C_TD_ACC_ORG);
    } else if (sliding && expr == TD3_EXPR_AUTO && !demon) {
        /* Playful tilted acid slide smirk! */
        int32_t mw = r * 46 / 100;
        int32_t my = cy + r * 32 / 100;
        int32_t tilt = r * 14 / 100;
        td_bold_line(cx - mw,     my + tilt / 2, cx,          my + tilt / 3, m_thick, C_TD_INK);
        td_bold_line(cx,          my + tilt / 3, cx + mw,     my - tilt,     m_thick, C_TD_INK);
        /* Cheek tick on the raised right corner */
        int32_t tick = r >= 50 ? 7 : 3;
        td_bold_line(cx + mw + tick, my - tilt + tick / 2, cx + mw - tick / 2, my - tilt - tick / 2,
                     m_thick, C_TD_INK);
    } else if (open_amt >= 45 && r >= 18) {
        /* Dynamic Open Singing Acid Grin! Mouth opens wider as the 303 filter sweeps! */
        int32_t mr_out2 = mr * mr;
        int32_t top_y = y_min + ((mr - y_min) * (100 - open_amt)) / 180;
        if (top_y < y_min + 1) top_y = y_min + 1;
        /* Solid black singing smile pocket */
        for (dy = top_y; dy <= mr; dy++) {
            int32_t py = cy + dy;
            if (py < 0 || py >= 120) continue;
            int32_t span = 0;
            while ((span + 1) * (span + 1) + dy * dy <= mr_out2)
                span++;
            if (span > 0)
                cv_rect(cx - span, py, span * 2 + 1, 1, C_TD_INK);
        }
        /* Inner vibrant acid tongue arc on big filter squelch / accents! */
        if (r >= 20 && open_amt >= 58) {
            int32_t tr = (mr * 52) / 100;
            int32_t ty = cy + mr - (tr / 2) - 1;
            int32_t tr2 = tr * tr;
            uint16_t tcol = demon ? C_TD_LED_ON : C_TD_ACC_ORG;
            for (dy = -tr / 2; dy <= tr / 3; dy++) {
                int32_t py = ty + dy;
                if (py < 0 || py >= 120) continue;
                for (dx = -tr; dx <= tr; dx++) {
                    if (dx * dx + dy * dy <= tr2 &&
                        dx * dx + (py - cy) * (py - cy) <= (mr - m_thick) * (mr - m_thick))
                        cv_pset(cx + dx, py, tcol);
                }
            }
        }
        /* Bold cheek dimples */
        int32_t tip_x = (mr * 92) / 100;
        int32_t tip_y = cy + top_y;
        int32_t tick = r >= 55 ? 9 : (r >= 26 ? 5 : 3);
        td_bold_line(cx - tip_x - tick, tip_y + tick / 2, cx - tip_x + tick / 2, tip_y - tick / 2, m_thick, C_TD_INK);
        td_bold_line(cx + tip_x + tick, tip_y + tick / 2, cx + tip_x - tick / 2, tip_y - tick / 2, m_thick, C_TD_INK);
    } else {
        /* Iconic Classic Behringer TD-3-AM Acid House Arc Smile + Cheek Dimples! */
        int32_t mr_out2 = mr * mr;
        int32_t mr_in2  = (mr - m_thick) * (mr - m_thick);
        for (dy = y_min; dy <= mr; dy++) {
            int32_t py = cy + dy;
            if (py < 0 || py >= 120) continue;
            for (dx = -mr; dx <= mr; dx++) {
                int32_t d2 = dx * dx + dy * dy;
                if (d2 <= mr_out2 && d2 >= mr_in2)
                    cv_pset(cx + dx, py, C_TD_INK);
            }
        }
        /* Cheek dimple corner strokes */
        int32_t tip_x = (mr * 92) / 100;
        int32_t tip_y = cy + y_min;
        int32_t tick = r >= 55 ? 9 : (r >= 26 ? 5 : 3);
        td_bold_line(cx - tip_x - tick, tip_y + tick / 2, cx - tip_x + tick / 2, tip_y - tick / 2, m_thick, C_TD_INK);
        td_bold_line(cx + tip_x + tick, tip_y + tick / 2, cx + tip_x - tick / 2, tip_y - tick / 2, m_thick, C_TD_INK);
    }
}

/* ================= Authentic Brushed-Silver Behringer TD-3 Rotary Knob ================= */
static void knob_sincos(int32_t val_0_1000, int32_t *sx_256, int32_t *cy_256)
{
    static const int16_t SIN25[25] = {
        -181, -213, -237, -251, -256, -251, -237, -213,
        -181, -142,  -98,  -50,    0,   50,   98,  142,
         181,  213,  237,  251,  256,  251,  237,  213, 181
    };
    static const int16_t COS25[25] = {
        -181, -142,  -98,  -50,    0,   50,   98,  142,
         181,  213,  237,  251,  256,  251,  237,  213,
         181,  142,   98,   50,    0,  -50,  -98, -142, -181
    };
    if (val_0_1000 < 0) val_0_1000 = 0;
    if (val_0_1000 > 1000) val_0_1000 = 1000;
    int32_t scaled = val_0_1000 * 24;
    int32_t idx = scaled / 1000;
    int32_t frac = scaled % 1000;
    if (idx >= 24) {
        *sx_256 = SIN25[24];
        *cy_256 = COS25[24];
    } else {
        *sx_256 = SIN25[idx] + ((SIN25[idx + 1] - SIN25[idx]) * frac) / 1000;
        *cy_256 = COS25[idx] + ((COS25[idx + 1] - COS25[idx]) * frac) / 1000;
    }
}

static void td_draw_knob(int32_t cx, int32_t cy, int32_t r, int32_t val_0_1000,
                         const char *label, int active)
{
    int32_t t, sx, cs;

    /* 1. Radial black tick marks around the 270-degree dial */
    for (t = 0; t <= 10; t++) {
        knob_sincos(t * 100, &sx, &cs);
        int32_t r0 = r + 2;
        int32_t r1 = r + ((t == 0 || t == 5 || t == 10) ? 5 : 4);
        int32_t x0 = cx + (sx * r0) / 256;
        int32_t y0 = cy - (cs * r0) / 256;
        int32_t x1 = cx + (sx * r1) / 256;
        int32_t y1 = cy - (cs * r1) / 256;
        cv_line(x0, y0, x1, y1, C_TD_INK);
    }

    /* 2. Active turn halo */
    if (active)
        td_ring(cx, cy, r + 2, r + 1, C_TD_LED_ON);

    /* 3. Drop shadow + serrated dark charcoal rubber skirt */
    td_fill_circle(cx + 1, cy + 1, r, C_TD_BG_DARK);
    td_fill_circle(cx, cy, r, C_TD_SILV_DK);

    /* 4. Brushed metallic aluminum cap */
    int32_t cap = r - 3;
    if (cap < 5) cap = 5;
    td_fill_circle(cx, cy, cap, C_TD_SILV_MID);
    td_fill_circle(cx, cy, cap - 1, C_TD_SILV);
    td_ring(cx - 1, cy - 1, cap - 2, cap - 3, C_TD_SILV_HI);

    /* 5. Crisp dark pointer line */
    knob_sincos(val_0_1000, &sx, &cs);
    int32_t px0 = cx + (sx * 2) / 256;
    int32_t py0 = cy - (cs * 2) / 256;
    int32_t px1 = cx + (sx * (r - 1)) / 256;
    int32_t py1 = cy - (cs * (r - 1)) / 256;
    td_thick_line(px0, py0, px1, py1, active ? C_TD_LED_ON : C_TD_INK);

    /* 6. Crisp black TD-3 label centered above knob */
    if (label && label[0]) {
        if (active) {
            int32_t tw = text_w(&FONT_T, label) + 6;
            cv_rect(cx - tw / 2, cy - r - 17, tw, 12, C_TD_INK);
            td_text_cx(cx - tw / 2, cy - r - 17, tw, &FONT_T, label, C_TD_BG);
        } else {
            td_text_cx(cx - 28, cy - r - 17, 56, &FONT_T, label, C_TD_INK);
        }
    }
}

/* ================= Smooth Animated Behringer TD-3 Horizontal Slide Switches ================= */
/* anim_0_8: 0 = left (SAW / OFF), 8 = right (SQUARE / ON) */
static void td_draw_wave_switch(int32_t x, int32_t y, uint8_t anim_0_8)
{
    int32_t ix = x + 3, iy = y + 2;
    cv_line(ix,     iy + 7, ix + 4, iy + 1, C_TD_INK);
    cv_line(ix + 4, iy + 1, ix + 4, iy + 7, C_TD_INK);
    cv_line(ix + 4, iy + 7, ix + 9, iy + 1, C_TD_INK);
    cv_line(ix + 9, iy + 1, ix + 9, iy + 7, C_TD_INK);

    int32_t sx = x + 16, sw = 24, sh = 11;
    cv_rect(sx, y, sw, sh, C_TD_INK);
    cv_rect(sx + 1, y + 1, sw - 2, sh - 2, C_TD_CHAR2);

    int32_t tx = sx + 2 + ((sw - 13) * (int32_t)anim_0_8) / 8;
    cv_rect(tx, y + 1, 9, sh - 2, C_TD_INK);
    td_vline(tx + 2, y + 2, sh - 4, C_TD_SILV_MID);
    td_vline(tx + 4, y + 2, sh - 4, C_TD_SILV_MID);
    td_vline(tx + 6, y + 2, sh - 4, C_TD_SILV_MID);

    int32_t qx = sx + sw + 3, qy = y + 2;
    td_vline(qx,     qy + 1, 6, C_TD_INK);
    td_hline(qx,     qy + 1, 5, C_TD_INK);
    td_vline(qx + 4, qy + 1, 6, C_TD_INK);
    td_hline(qx + 4, qy + 6, 5, C_TD_INK);
    td_vline(qx + 8, qy + 1, 6, C_TD_INK);
}

static void td_draw_dist_switch(int32_t x, int32_t y, uint8_t anim_0_8)
{
    int32_t sw = 24, sh = 11;
    cv_rect(x, y, sw, sh, C_TD_INK);
    cv_rect(x + 1, y + 1, sw - 2, sh - 2, anim_0_8 >= 4u ? C_TD_ACC_ORG : C_TD_CHAR2);
    int32_t tx = x + 2 + ((sw - 13) * (int32_t)anim_0_8) / 8;
    cv_rect(tx, y + 1, 9, sh - 2, C_TD_INK);
    td_vline(tx + 2, y + 2, sh - 4, C_TD_SILV);
    td_vline(tx + 4, y + 2, sh - 4, C_TD_SILV);
    td_vline(tx + 6, y + 2, sh - 4, C_TD_SILV);
}

/* ================= 16 Silver TD-3 Step Buttons + Red LEDs Strip ================= */
static void td_draw_step_strip(int32_t y0, const td3_pattern_t *pat, const td3_seq_t *seq,
                               int show_cursor)
{
    uint32_t s;
    uint8_t len = pat->length ? pat->length : 16u;
    const int32_t x0 = 8;
    const int32_t pitch = 14;

    for (s = 0; s < 16u; s++) {
        int32_t sx = x0 + (int32_t)s * pitch;
        const td3_step_t *st = &pat->steps[s];
        uint8_t flags = st->flags;
        int in_len  = (s < len);
        int is_play = (seq->playing && (seq->cur_step == s));
        int is_cur  = (show_cursor && (seq->edit_step == s));
        int is_rest = (flags & TD3_SF_REST) != 0u;
        int is_tie  = (flags & TD3_SF_TIE) != 0u;
        int is_acc  = (flags & TD3_SF_ACCENT) != 0u;
        int is_sld  = (flags & TD3_SF_SLIDE) != 0u;

        int led_on = is_play || (is_cur && !seq->playing) || (in_len && !is_rest && is_acc && !seq->playing);
        uint16_t led_col = is_play ? C_TD_LED_ON : (is_cur ? C_WHITE : C_TD_LED_ON);
        td_led(sx + 6, y0 + 4, 2, led_on, led_col);

        int32_t by = y0 + 10;
        int32_t bh = 25;
        uint16_t cap_bg;
        if (!in_len)
            cap_bg = C_TD_BG_DARK;
        else if (is_play)
            cap_bg = C_TD_LED_ON;
        else if (is_cur)
            cap_bg = C_TD_CHAR;
        else if (is_rest)
            cap_bg = C_TD_SILV_MID;
        else
            cap_bg = C_TD_SILV;

        cv_rect(sx, by, 12, bh, C_TD_INK);
        cv_rect(sx + 1, by + 1, 10, bh - 2, cap_bg);
        if (in_len && !is_cur && !is_play && !is_rest)
            td_hline(sx + 1, by + 1, 10, C_TD_SILV_HI);

        if (in_len && !is_rest) {
            int32_t norm = ((int32_t)st->note - 24) * 14 / 36;
            if (norm < 1) norm = 1;
            if (norm > 14) norm = 14;
            uint16_t bar_col = is_play ? C_TD_BG : (is_cur ? C_TD_BG : (is_acc ? C_TD_ACC_ORG : C_TD_INK));
            if (is_tie)
                cv_rect(sx + 2, by + 12, 8, 2, bar_col);
            else
                cv_rect(sx + 3, by + 19 - norm, 6, norm, bar_col);
            if (is_acc)
                cv_rect(sx + 2, by + 2, 8, 2, is_play ? C_WHITE : C_TD_LED_ON);
            if (is_sld) {
                cv_rect(sx + 6, by + bh - 4, 8, 2, C_TD_INK);
                cv_rect(sx + 7, by + bh - 3, 6, 1, C_TD_BG);
            }
        } else if (in_len && is_rest) {
            cv_rect(sx + 5, by + 11, 2, 2, C_TD_SILV_DK);
        }

        if ((s & 3u) == 0u)
            cv_rect(sx + 4, by + bh + 2, 4, 2, C_TD_INK);
        else
            cv_rect(sx + 5, by + bh + 2, 2, 1, C_TD_BG_DARK);
    }
}

/* ================= Live Waveform Oscilloscope Widget ================= */
static void td_draw_scope(int32_t x, int32_t y, int32_t w, int32_t h,
                          const td3_meter_t *meter, uint8_t dist_on)
{
    int32_t i;
    cv_rect(x, y, w, h, C_TD_INK);
    cv_rect(x + 1, y + 1, w - 2, h - 2, C_TD_SCOPE_BG);
    int32_t mid = y + h / 2;
    td_hline(x + 2, mid, w - 4, C_TD_SCOPE_GRD);
    td_vline(x + w / 2, y + 2, h - 4, C_TD_SCOPE_GRD);

    uint16_t wave_col = (dist_on && meter->clip_flash) ? C_TD_LED_ON
                      : (dist_on ? C_TD_ACC_ORG : C_TD_BG);
    int32_t prev_x = x + 2;
    int32_t prev_y = mid;
    int32_t amp = (h - 6) / 2;
    int32_t inner_w = w - 4;
    for (i = 0; i < inner_w; i++) {
        uint32_t idx = (uint32_t)i * TD3_SCOPE_N / (uint32_t)inner_w;
        int32_t sv = (int32_t)meter->scope[idx];
        int32_t px = x + 2 + i;
        int32_t py = mid - (sv * amp) / 127;
        if (py < y + 2) py = y + 2;
        if (py > y + h - 3) py = y + h - 3;
        if (i > 0)
            cv_line(prev_x, prev_y, px, py, wave_col);
        else
            cv_pset(px, py, wave_col);
        prev_x = px;
        prev_y = py;
    }
}

/* ================= Custom Yellow TD-3-AM Static Boot Splash ================= */
void td3_ui_draw_splash(void)
{
    /* Top half: y = 0..119 */
    cv_begin(240, 120, C_TD_BG);
    td_frame(4, 4, 232, 116, C_TD_INK);
    td_frame(6, 6, 228, 114, C_TD_INK);
    cv_rect(5, 118, 230, 2, C_TD_BG);
    td_vline(4, 118, 2, C_TD_INK);
    td_vline(6, 118, 2, C_TD_INK);
    td_vline(233, 118, 2, C_TD_INK);
    td_vline(235, 118, 2, C_TD_INK);

    td_draw_logo(34, 22, 3);
    td_bar(170, 22, 38, 30, "", C_TD_INK, C_TD_BG);
    td_text_cx(170, 25, 38, &FONT_M, "AM", C_TD_BG);

    td_hline(18, 62, 204, C_TD_INK);
    td_text_cx(0, 70, 240, &FONT_B, "ANALOG BASS LINE SYNTH", C_TD_INK);
    td_text_cx(0, 90, 240, &FONT_XS, "VCO / DIODE VCF / DS-1 DISTORTION", C_TD_CHAR);
    cv_blit(0, 0);

    /* Bottom half: y = 120..239 */
    cv_begin(240, 120, C_TD_BG);
    td_vline(4, 0, 116, C_TD_INK);
    td_vline(6, 0, 114, C_TD_INK);
    td_vline(233, 0, 114, C_TD_INK);
    td_vline(235, 0, 116, C_TD_INK);
    td_hline(4, 115, 232, C_TD_INK);
    td_hline(6, 113, 228, C_TD_INK);

    td_led(120, 12, 4, 1, C_TD_LED_ON);
    td_draw_smiley_live(120, 58, 34, 0, 0, 0, 0, 0u, 0, 0);

    td_bar(26, 98, 188, 13, "M-VAVE FM-1  CUSTOM FIRMWARE", C_TD_CHAR, C_TD_BG);
    cv_blit(0, 120);
    lcd_sync();
}

/* ================= Animated Power-On Acid Wake-Up Sequence ================= */
static void draw_boot_anim(const td3_ui_t *u, uint32_t now_ms)
{
    uint32_t t = now_ms >= u->boot_start_ms ? (now_ms - u->boot_start_ms) : 0u;
    td3_ui_t tmp = *u;

    /* Springy overshoot radius pop (0..320 ms: 12 -> 38 -> 34) */
    int32_t r = 34;
    if (t < 220u)
        r = 12 + (int32_t)(t * 26u / 220u);
    else if (t < 320u)
        r = 38 - (int32_t)((t - 220u) * 4u / 100u);

    /* Wake-up choreography: blink -> acid chime wide smile -> cheeky wink! */
    tmp.expr_override = TD3_EXPR_AUTO;
    tmp.expr_until = 0u;
    tmp.blink_until = 0u;
    tmp.eye_x = 0;
    tmp.eye_y = 0;
    if (t < 240u) {
        tmp.blink_until = now_ms + 50u;          /* Eyes closed while popping in */
    } else if (t >= 320u && t < 560u) {
        tmp.eye_x = -65 + (int16_t)((t - 320u) * 130u / 240u); /* Curious left-to-right glance */
    } else if (t >= 800u && t < 1180u) {
        tmp.expr_override = TD3_EXPR_WINK;       /* Cheeky TD-3-AM wink! */
        tmp.expr_until = now_ms + 50u;
        tmp.spark_until = now_ms + 50u;
    }

    /* Top half (y = 0..119) */
    cv_begin(240, 120, C_TD_BG);
    td_frame(4, 4, 232, 116, C_TD_INK);
    td_frame(6, 6, 228, 114, C_TD_INK);
    cv_rect(5, 118, 230, 2, C_TD_BG);
    td_vline(4, 118, 2, C_TD_INK); td_vline(6, 118, 2, C_TD_INK);
    td_vline(233, 118, 2, C_TD_INK); td_vline(235, 118, 2, C_TD_INK);

    td_draw_logo(34, 22, 3);
    td_bar(170, 22, 38, 30, "", C_TD_INK, C_TD_BG);
    td_text_cx(170, 25, 38, &FONT_M, "AM", C_TD_BG);

    td_hline(18, 62, 204, C_TD_INK);
    td_text_cx(0, 70, 240, &FONT_B, "ANALOG BASS LINE SYNTH", C_TD_INK);
    td_text_cx(0, 90, 240, &FONT_XS,
               t >= 800u ? "ACID READY  -  PRESS ANY KEY" : "WARMING UP DIODE LADDER...",
               C_TD_CHAR);
    cv_blit(0, 0);

    /* Bottom half (y = 120..239) */
    cv_begin(240, 120, C_TD_BG);
    td_vline(4, 0, 116, C_TD_INK); td_vline(6, 0, 114, C_TD_INK);
    td_vline(233, 0, 114, C_TD_INK); td_vline(235, 0, 116, C_TD_INK);
    td_hline(4, 115, 232, C_TD_INK); td_hline(6, 113, 228, C_TD_INK);

    /* Expanding acid wake-up ring behind Smiley */
    if (t >= 260u && t < 900u) {
        int32_t rr = 34 + (int32_t)((t - 260u) * 32u / 640u);
        td_ring(120, 58, rr, rr - 2, C_TD_BG_DARK);
    }
    td_led(120, 12, 4, (t >= 220u), C_TD_LED_ON);
    td_draw_smiley_live(120, 58, r, &tmp, 0, 0, 0, now_ms, 0, 1);

    /* Animated 16-segment LED-wave progress strip along bottom */
    int32_t fill_w = (int32_t)(t * 184u / 1300u);
    if (fill_w > 184) fill_w = 184;
    cv_rect(26, 98, 188, 12, C_TD_INK);
    cv_rect(28, 100, 184, 8, C_TD_CHAR);
    if (fill_w > 0)
        cv_rect(28, 100, fill_w, 8, t >= 800u ? C_TD_LED_ON : C_TD_BG);
    cv_blit(0, 120);
}

/* ================= VIEW 0: MAIN TD-3-AM FACEPLATE (HOME) ================= */
static void draw_main_top(const td3_ui_t *u, const td3_settings_t *cfg,
                          const td3_seq_t *seq, const td3_meter_t *meter, uint32_t now_ms)
{
    char buf[24], num[12];
    int active_k = (now_ms < u->active_knob_until) ? (int)u->active_knob : -1;

    cv_begin(240, 120, C_TD_BG);

    /* Top Header Strip (y=0..21) */
    td_draw_logo(5, 5, 1);
    td_bar(52, 4, 22, 13, "AM", C_TD_INK, C_TD_BG);

    if (u->riser_active) {
        /* Live Acid Drop Tension Riser bar! */
        td_bar(78, 3, 158, 15, "", C_TD_INK, C_TD_BG);
        int32_t rw = (int32_t)(u->riser_pct * 154u / 100u);
        if (rw > 0) cv_rect(80, 5, rw, 11, C_TD_LED_ON);
        td_text_cx(78, 4, 158, &FONT_XS, "ACID DROP RISER!", C_WHITE);
    } else if (now_ms < u->toast_until) {
        td_bar(78, 3, 158, 15, "", C_TD_INK, C_TD_BG);
        int32_t x = cv_text(84, 4, &FONT_XS, u->toast_a, C_TD_BG);
        cv_text(x + 6, 4, &FONT_XS, u->toast_b, C_WHITE);
    } else {
        td3_pat_label(seq->cur_pat, buf);
        if (seq->chain_ab) td_cat(buf, "+");
        td_bar(78, 3, 44, 15, buf, C_TD_CHAR, C_TD_BG);

        td_int((int32_t)(cfg->bpm_x10 / 10u), buf);
        td_cat(buf, seq->ext_clock_active ? " EXT" : " BPM");
        cv_text(126, 4, &FONT_XS, buf, C_TD_INK);

        td_note(meter->current_note, num);
        td_bar(186, 3, 34, 15, num, meter->accent_active ? C_TD_ACC_ORG : C_TD_CHAR,
               meter->accent_active ? C_WHITE : C_TD_BG);
        td_led(229, 10, 4, seq->playing, seq->bar_led ? C_TD_LED_ON : C_TD_LED_GRN);
    }
    td_hline(4, 21, 232, C_TD_INK);

    /* Upper Knob Deck (y=22..95): K1..K4 */
    td_draw_knob( 30, 58, 16, (int32_t)cfg->cutoff,    "CUTOFF", active_k == 0);
    td_draw_knob( 90, 58, 16, (int32_t)cfg->resonance, "RESO",   active_k == 1);
    td_draw_knob(150, 58, 16, (int32_t)cfg->env_mod,   "ENVMOD", active_k == 2);
    td_draw_knob(210, 58, 16, (int32_t)cfg->decay,     "DECAY",  active_k == 3);

    static const int32_t KX[4] = {30, 90, 150, 210};
    uint16_t kvals[4] = {cfg->cutoff, cfg->resonance, cfg->env_mod, cfg->decay};
    for (int i = 0; i < 4; i++) {
        td_int((int32_t)(kvals[i] / 10u), buf);
        td_cat(buf, "%");
        td_text_cx(KX[i] - 20, 81, 40, &FONT_T, buf, (active_k == i) ? C_TD_LED_ON : C_TD_CHAR);
    }

    /* Section divider into middle iconic TD-3 panel */
    td_hline(4, 96, 232, C_TD_INK);

    td_frame(4, 99, 65, 13, C_TD_INK);
    td_text_cx(4, 99, 65, &FONT_T, "WAVEFORM", C_TD_INK);
    td_vline(71, 97, 23, C_TD_INK);

    td_frame(74, 99, 57, 13, C_TD_INK);
    td_text_cx(74, 99, 57, &FONT_T, "ACCENT", C_TD_INK);
    td_vline(133, 97, 23, C_TD_INK);

    /* Red TEMPO LED directly above the Living Acid Smiley */
    td_led(160, 107, 4, seq->beat_led > 0u || u->riser_active, C_TD_LED_ON);
    td_vline(186, 97, 23, C_TD_INK);

    td_frame(189, 99, 47, 13, C_TD_INK);
    td_text_cx(189, 99, 47, &FONT_T, "DIST", C_TD_INK);

    cv_blit(0, 0);
}

static void draw_main_bottom(const td3_ui_t *u, const td3_settings_t *cfg,
                             const td3_bank_t *bank, const td3_seq_t *seq,
                             const td3_meter_t *meter, uint32_t now_ms)
{
    char buf[32], t2[12];
    int active_k = (now_ms < u->active_knob_until) ? (int)u->active_knob : -1;
    const td3_pattern_t *pat = &bank->patterns[seq->cur_pat % TD3_NUM_PATTERNS];

    cv_begin(240, 120, C_TD_BG);

    td_vline(71, 0, 50, C_TD_INK);
    td_vline(133, 0, 50, C_TD_INK);
    td_vline(186, 0, 50, C_TD_INK);

    /* Box 1: Smooth animated WAVEFORM slide switch + TUNE readout */
    td_draw_wave_switch(7, 6, u->wave_anim);
    cv_text(6, 23, &FONT_T, cfg->waveform ? "SQUARE" : "SAWTOOTH", C_TD_INK);
    buf[0] = 0;
    td_cat(buf, "TUNE ");
    if (cfg->tune > 0) td_cat(buf, "+");
    td_int(cfg->tune, t2);
    td_cat(buf, t2);
    cv_text(6, 36, &FONT_T, buf, C_TD_CHAR);

    /* Box 2: ACCENT silver knob */
    td_draw_knob(103, 21, 14, (int32_t)cfg->accent, "", active_k == 4);
    td_int((int32_t)(cfg->accent / 10u), buf);
    td_cat(buf, "%");
    td_text_cx(76, 38, 54, &FONT_T, buf, (active_k == 4) ? C_TD_LED_ON : C_TD_INK);

    /* Box 3: THE LIVING, SOUND-REACTIVE ACID SMILEY (screen y=144 => local y=23)! */
    td_draw_smiley_live(160, 23, 21, u, cfg, seq, meter, now_ms, 0, 1);

    /* Box 4: Smooth animated DISTORTION slide switch + red LED + drive bar */
    td_led(212, 6, 3, cfg->dist_on, C_TD_LED_ON);
    td_draw_dist_switch(200, 14, u->dist_anim);
    td_text_cx(189, 28, 47, &FONT_T, cfg->dist_on ? "ON" : "OFF", cfg->dist_on ? C_TD_LED_ON : C_TD_CHAR);
    cv_rect(192, 41, 41, 5, C_TD_INK);
    cv_rect(193, 42, (int32_t)(cfg->dist_drive * 39u / 1000u), 3, cfg->dist_on ? C_TD_LED_ON : C_TD_SILV_MID);

    /* Divider into Bottom 16-Step Sequencer Deck */
    td_hline(4, 51, 232, C_TD_INK);

    buf[0] = 0;
    td_cat(buf, td3_mode_name(seq->mode));
    if (seq->live_rec_armed) td_cat(buf, " [REC]");
    td_bar(4, 54, 108, 13, buf, seq->live_rec_armed ? C_TD_LED_ON : C_TD_CHAR,
           seq->live_rec_armed ? C_WHITE : C_TD_BG);

    buf[0] = 0;
    if (u->aftertouch > 12u) {
        /* Live expressive aftertouch bar indicator! */
        td_cat(buf, "PRESS ");
        td_int((int32_t)(u->aftertouch * 100u / 127u), t2);
        td_cat(buf, t2);
        td_cat(buf, "%");
        td_bar(116, 54, 120, 13, buf, C_TD_ACC_ORG, C_WHITE);
    } else {
        td_int(pat->length, t2); td_cat(buf, t2); td_cat(buf, pat->triplet ? "T " : "ST ");
        if (cfg->transpose != 0) {
            td_cat(buf, "TR");
            if (cfg->transpose > 0) td_cat(buf, "+");
            td_int(cfg->transpose, t2);
            td_cat(buf, t2);
        } else {
            td_cat(buf, cfg->waveform ? "SQR" : "SAW");
            if (seq->dirty) td_cat(buf, " *");
        }
        td_bar(116, 54, 120, 13, buf, C_TD_CHAR, C_TD_BG);
    }

    td_draw_step_strip(69, pat, seq, 0);
    td_bar(4, 107, 232, 12, "EDIT:WAVE  ENV:DIST  ARP:RAND  SEQ:EDIT", C_TD_INK, C_TD_BG);

    cv_blit(0, 120);
}

/* ================= VIEW 1: DISTORTION & LIVE OSCILLOSCOPE (FX) ================= */
static void draw_dist_view(const td3_ui_t *u, const td3_settings_t *cfg,
                           const td3_seq_t *seq, const td3_meter_t *meter, uint32_t now_ms)
{
    char buf[28], num[12];
    int active_k = (now_ms < u->active_knob_until) ? (int)u->active_knob : -1;

    cv_begin(240, 120, C_TD_BG);
    td_bar(4, 4, 144, 16, "TD-3-AM  DISTORTION", C_TD_INK, C_TD_BG);
    td_led(160, 12, 4, cfg->dist_on, C_TD_LED_ON);
    td_draw_dist_switch(171, 6, u->dist_anim);
    td_bar(201, 5, 34, 14, cfg->dist_on ? "ON" : "OFF",
           cfg->dist_on ? C_TD_LED_ON : C_TD_CHAR,
           cfg->dist_on ? C_WHITE : C_TD_BG);
    td_hline(4, 23, 232, C_TD_INK);

    td_draw_knob( 44, 64, 20, (int32_t)cfg->dist_drive, "DISTORTION", active_k == 0);
    td_draw_knob(120, 64, 20, (int32_t)cfg->dist_tone,  "TONE",       active_k == 1);
    td_draw_knob(196, 64, 20, (int32_t)cfg->dist_level, "LEVEL",      active_k == 2);

    td_int((int32_t)(cfg->dist_drive / 10u), buf); td_cat(buf, "%");
    td_text_cx(20, 91, 48, &FONT_XS, buf, C_TD_INK);
    td_int((int32_t)(cfg->dist_tone / 10u), buf); td_cat(buf, "%");
    td_text_cx(96, 91, 48, &FONT_XS, buf, C_TD_INK);
    td_int((int32_t)(cfg->dist_level / 10u), buf); td_cat(buf, "%");
    td_text_cx(172, 91, 48, &FONT_XS, buf, C_TD_INK);

    td_hline(4, 111, 232, C_TD_INK);
    cv_blit(0, 0);

    cv_begin(240, 120, C_TD_BG);
    cv_text(8, 0, &FONT_T, "ANALOG OUTPUT SCOPE", C_TD_INK);
    buf[0] = 0;
    td_cat(buf, "VCF ");
    td_int((int32_t)meter->cutoff_hz, num);
    td_cat(buf, num);
    td_cat(buf, " HZ");
    cv_text(232 - text_w(&FONT_T, buf), 0, &FONT_T, buf, C_TD_CHAR);

    td_draw_scope(6, 14, 228, 56, meter, cfg->dist_on);

    td_bar(6, 75, 228, 12, "ACID CIRCUIT MODS  (STOCK = ALL OFF)", C_TD_CHAR, C_TD_BG);

    buf[0] = 0; td_cat(buf, "SUB:");
    if (cfg->mod_sub == 0u) td_cat(buf, "OFF");
    else { td_int(cfg->mod_sub, num); td_cat(buf, num); }
    td_bar(6, 90, 72, 15, buf, cfg->mod_sub ? C_TD_ACC_ORG : C_TD_SILV,
           cfg->mod_sub ? C_WHITE : C_TD_INK);

    td_bar(84, 90, 72, 15, cfg->mod_overdrive ? "VCF OD:ON" : "VCF OD:OFF",
           cfg->mod_overdrive ? C_TD_ACC_ORG : C_TD_SILV,
           cfg->mod_overdrive ? C_WHITE : C_TD_INK);

    td_bar(162, 90, 72, 15, cfg->mod_accent_sweep ? "SWEEP:HI" : "SWEEP:STD",
           cfg->mod_accent_sweep ? C_TD_ACC_ORG : C_TD_SILV,
           cfg->mod_accent_sweep ? C_WHITE : C_TD_INK);

    td_bar(4, 108, 232, 11, "FX/ENV:TOGGLE  K4:SUB  EDIT:OD  LFO:SWP", C_TD_INK, C_TD_BG);
    (void)seq;
    cv_blit(0, 120);
}

/* ================= VIEW 2: STEP SEQUENCER — PITCH / TIME / GRID (SEQ) ================= */
static void draw_seq_view(const td3_ui_t *u, const td3_settings_t *cfg,
                          const td3_bank_t *bank, const td3_seq_t *seq, uint32_t now_ms)
{
    char buf[32], num[12];
    const td3_pattern_t *pat = &bank->patterns[seq->cur_pat % TD3_NUM_PATTERNS];
    uint8_t es = seq->edit_step % (pat->length ? pat->length : 16u);
    const td3_step_t *st = &pat->steps[es];
    uint8_t fl = st->flags;
    int is_rest = (fl & TD3_SF_REST) != 0u;
    int is_tie  = (fl & TD3_SF_TIE) != 0u;
    int is_acc  = (fl & TD3_SF_ACCENT) != 0u;
    int is_sld  = (fl & TD3_SF_SLIDE) != 0u;

    cv_begin(240, 120, C_TD_BG);

    td_bar(4, 4, 118, 15, td3_mode_name(seq->mode),
           (seq->mode == TD3_MODE_PITCH_WR || seq->mode == TD3_MODE_TIME_WR) ? C_TD_LED_ON : C_TD_INK,
           (seq->mode == TD3_MODE_PITCH_WR || seq->mode == TD3_MODE_TIME_WR) ? C_WHITE : C_TD_BG);

    td3_pat_label(seq->cur_pat, buf);
    td_cat(buf, "  ");
    td_int(pat->length, num); td_cat(buf, num);
    td_cat(buf, pat->triplet ? "T" : "S");
    td_bar(126, 4, 72, 15, buf, C_TD_CHAR, C_TD_BG);

    td_led(212, 11, 4, seq->playing, C_TD_LED_GRN);
    td_led(227, 11, 4, seq->beat_led > 0u, C_TD_LED_ON);
    td_hline(4, 22, 232, C_TD_INK);

    cv_rect(6, 26, 228, 48, C_TD_INK);
    cv_rect(7, 27, 226, 46, C_TD_BG_DARK);

    buf[0] = 0; td_cat(buf, "STEP ");
    if (es + 1u < 10u) td_cat(buf, "0");
    td_int((int32_t)(es + 1u), num); td_cat(buf, num);
    cv_text(12, 30, &FONT_XS, buf, C_TD_INK);

    if (is_rest) {
        cv_text(12, 46, &FONT_M, "REST", C_TD_CHAR);
    } else if (is_tie) {
        cv_text(12, 46, &FONT_M, "TIE", C_TD_INK);
    } else {
        td_note((int32_t)st->note, buf);
        cv_text(12, 45, &FONT_M, buf, C_TD_INK);
    }

    const char *gate_str = is_rest ? "REST" : (is_tie ? "TIE" : "NOTE");
    td_bar(92, 31, 64, 17, gate_str, is_rest ? C_TD_SILV_MID : C_TD_CHAR,
           is_rest ? C_TD_INK : C_TD_BG);

    int32_t oct_rel = ((int32_t)st->note / 12) - 3;
    buf[0] = 0; td_cat(buf, "OCT ");
    if (oct_rel > 0) td_cat(buf, "+");
    td_int(oct_rel, num); td_cat(buf, num);
    td_bar(162, 31, 66, 17, buf, C_TD_CHAR, C_TD_BG);

    cv_rect(92, 52, 64, 17, C_TD_INK);
    cv_rect(93, 53, 62, 15, is_acc ? C_TD_ACC_ORG : C_TD_SILV);
    td_led(101, 60, 3, is_acc, C_TD_LED_ON);
    cv_text(108, 54, &FONT_T, "ACCENT", is_acc ? C_WHITE : C_TD_INK);

    cv_rect(162, 52, 66, 17, C_TD_INK);
    cv_rect(163, 53, 64, 15, is_sld ? C_TD_CHAR : C_TD_SILV);
    td_led(171, 60, 3, is_sld, C_TD_LED_ON);
    cv_text(178, 54, &FONT_T, "SLIDE", is_sld ? C_TD_BG : C_TD_INK);

    {
        static const uint8_t W_PC[8] = {0, 2, 4, 5, 7, 9, 11, 12};
        static const uint8_t B_PC[5] = {1, 3, 6, 8, 10};
        static const uint8_t B_AT[5] = {0, 1, 3, 4, 5};
        int32_t pc = is_rest ? -1 : ((int32_t)st->note % 12);
        int32_t kx0 = 8, kw = 28;
        int i;
        static const char *const WL[8] = {"C", "D", "E", "F", "G", "A", "B", "C"};
        for (i = 0; i < 8; i++) {
            int lit = (pc == (int32_t)(W_PC[i] % 12) && i < 7);
            int32_t kx = kx0 + i * kw;
            cv_rect(kx, 80, kw - 2, 36, C_TD_INK);
            cv_rect(kx + 1, 81, kw - 4, 34, lit ? C_TD_LED_ON : C_TD_SILV);
            td_text_cx(kx, 102, kw - 2, &FONT_T, WL[i], lit ? C_WHITE : C_TD_INK);
        }
        for (i = 0; i < 5; i++) {
            int lit = (pc == (int32_t)B_PC[i]);
            int32_t bx = kx0 + (int32_t)B_AT[i] * kw + kw - 9;
            cv_rect(bx, 80, 16, 21, C_TD_INK);
            cv_rect(bx + 1, 81, 14, 19, lit ? C_TD_LED_ON : C_TD_CHAR);
            td_led(bx + 8, 95, 2, lit, C_WHITE);
        }
    }

    (void)u; (void)cfg; (void)now_ms;
    cv_blit(0, 0);

    cv_begin(240, 120, C_TD_BG);

    td_bar(  4, 4, 55, 14, "K1:NOTE", C_TD_CHAR, C_TD_BG);
    td_bar( 63, 4, 55, 14, "K2:OCT",  C_TD_CHAR, C_TD_BG);
    td_bar(122, 4, 55, 14, "K3:GATE", C_TD_CHAR, C_TD_BG);
    td_bar(181, 4, 55, 14, "K4:A/S",  C_TD_CHAR, C_TD_BG);

    cv_rect(8, 24, 224, 30, C_TD_INK);
    cv_rect(9, 25, 222, 28, C_TD_SCOPE_BG);
    for (uint32_t s = 0; s < 16u; s++) {
        int32_t sx = 9 + (int32_t)s * 14;
        if (s < pat->length && !(pat->steps[s].flags & TD3_SF_REST)) {
            int32_t ny = 50 - (((int32_t)pat->steps[s].note - 24) * 22 / 36);
            if (ny < 27) ny = 27;
            if (ny > 49) ny = 49;
            uint16_t col = (seq->playing && seq->cur_step == s) ? C_TD_LED_ON
                         : (s == es ? C_WHITE
                         : ((pat->steps[s].flags & TD3_SF_ACCENT) ? C_TD_ACC_ORG : C_TD_BG));
            cv_rect(sx + 1, ny, 11, 3, col);
            if (pat->steps[s].flags & TD3_SF_SLIDE)
                cv_rect(sx + 10, ny + 1, 5, 1, C_TD_BG_HI);
        }
    }

    td_draw_step_strip(60, pat, seq, 1);
    td_bar(4, 106, 232, 13, "REC:PITCH  EDIT:TIME  ENV:ACC  LFO:SLD", C_TD_INK, C_TD_BG);
    cv_blit(0, 120);
}

/* ================= VIEW 3: GLOBAL / TRACK / SYNC / MIDI (GLO) ================= */
#define GLO_NITEMS 11u
static void draw_glo_view(const td3_ui_t *u, const td3_settings_t *cfg,
                          const td3_bank_t *bank, const td3_seq_t *seq)
{
    char val[24], num[12];
    const td3_pattern_t *pat = &bank->patterns[seq->cur_pat % TD3_NUM_PATTERNS];

    static const char *const ITEMS[GLO_NITEMS] = {
        "PLAY MODE", "PATTERN GROUP", "TRACK CHAIN", "PAT LENGTH",
        "TRIPLET 3/4", "SWING", "CLOCK SYNC", "MIDI CHANNEL",
        "MIDI OUTPUT", "RAND SCALE", "BLUETOOTH MIDI"
    };

    cv_begin(240, 120, C_TD_BG);
    td_bar(4, 4, 152, 15, "TD-3-AM  GLOBAL & TRACK", C_TD_INK, C_TD_BG);
    val[0] = 0; td_cat(val, "CPU "); td_int((int32_t)plat_cpu_pct(), num); td_cat(val, num); td_cat(val, "%");
    td_bar(160, 4, 76, 15, val, C_TD_CHAR, C_TD_BG);
    td_hline(4, 22, 232, C_TD_INK);

    td_frame(6, 26, 110, 42, C_TD_INK);
    td_bar(8, 28, 106, 11, "TRACK / PAT GRP", C_TD_CHAR, C_TD_BG);
    {
        static const char *const G[4] = {"I", "II", "III", "IV"};
        uint8_t grp = (seq->cur_pat >> 4) & 3u;
        for (int g = 0; g < 4; g++) {
            td_bar(10 + g * 26, 44, 23, 18, G[g],
                   g == (int)grp ? C_TD_LED_ON : C_TD_SILV,
                   g == (int)grp ? C_WHITE : C_TD_INK);
        }
    }

    td_frame(122, 26, 112, 42, C_TD_INK);
    td_bar(124, 28, 108, 11, "SYNC / CHAIN", C_TD_CHAR, C_TD_BG);
    td_bar(126, 44, 48, 18, td3_sync_name(cfg->sync_mode), C_TD_INK, C_TD_BG);
    td_bar(178, 44, 52, 18, seq->chain_ab ? "A+B ON" : "SINGLE",
           seq->chain_ab ? C_TD_ACC_ORG : C_TD_SILV,
           seq->chain_ab ? C_WHITE : C_TD_INK);

    uint32_t scroll = u->glo_cursor >= 4u ? (uint32_t)(u->glo_cursor - 3u) : 0u;
    if (scroll + 6u > GLO_NITEMS) scroll = GLO_NITEMS - 6u;

    for (uint32_t r = 0; r < 2u; r++) {
        uint32_t idx = scroll + r;
        int sel = (idx == u->glo_cursor);
        int32_t ry = 77 + (int32_t)r * 21;
        cv_rect(6, ry, 228, 19, sel ? C_TD_INK : C_TD_BG_DARK);
        cv_text(12, ry + 2, &FONT_XS, ITEMS[idx], sel ? C_TD_BG : C_TD_INK);

        val[0] = 0;
        switch (idx) {
        case 0: td_cat(val, seq->mode == TD3_MODE_TRACK_PLAY ? "TRACK PLAY" : "PATTERN PLAY"); break;
        case 1: td_cat(val, ((seq->cur_pat >> 4) == 0u) ? "GROUP I" : ((seq->cur_pat >> 4) == 1u) ? "GROUP II" :
                           ((seq->cur_pat >> 4) == 2u) ? "GROUP III" : "GROUP IV"); break;
        case 2: td_cat(val, "TRACK "); td_int(cfg->track + 1, num); td_cat(val, num); break;
        case 3: td_int(pat->length, val); td_cat(val, " STEPS"); break;
        case 4: td_cat(val, pat->triplet ? "ON (12)" : "OFF (16)"); break;
        case 5: td_int(pat->swing, val); td_cat(val, "%"); break;
        case 6: td_cat(val, td3_sync_name(cfg->sync_mode)); break;
        case 7: td_cat(val, "CH "); td_int(cfg->midi_ch + 1, num); td_cat(val, num); break;
        case 8: td_cat(val, cfg->midi_out ? "ON" : "OFF"); break;
        case 9: td_cat(val, td3_scale_name(cfg->rand_scale)); break;
        case 10: td_cat(val, cfg->ble_off ? "OFF" : (plat_ble_connected() ? "CONNECTED" : "READY")); break;
        default: break;
        }
        cv_text(226 - text_w(&FONT_XS, val), ry + 2, &FONT_XS, val, sel ? C_WHITE : C_TD_CHAR);
    }
    cv_blit(0, 0);

    cv_begin(240, 120, C_TD_BG);
    for (uint32_t r = 2u; r < 6u; r++) {
        uint32_t idx = scroll + r;
        int sel = (idx == u->glo_cursor);
        int32_t ry = (int32_t)(r - 2u) * 21;
        cv_rect(6, ry, 228, 19, sel ? C_TD_INK : C_TD_BG_DARK);
        cv_text(12, ry + 2, &FONT_XS, ITEMS[idx], sel ? C_TD_BG : C_TD_INK);

        val[0] = 0;
        switch (idx) {
        case 0: td_cat(val, seq->mode == TD3_MODE_TRACK_PLAY ? "TRACK PLAY" : "PATTERN PLAY"); break;
        case 1: td_cat(val, ((seq->cur_pat >> 4) == 0u) ? "GROUP I" : ((seq->cur_pat >> 4) == 1u) ? "GROUP II" :
                           ((seq->cur_pat >> 4) == 2u) ? "GROUP III" : "GROUP IV"); break;
        case 2: td_cat(val, "TRACK "); td_int(cfg->track + 1, num); td_cat(val, num); break;
        case 3: td_int(pat->length, val); td_cat(val, " STEPS"); break;
        case 4: td_cat(val, pat->triplet ? "ON (12)" : "OFF (16)"); break;
        case 5: td_int(pat->swing, val); td_cat(val, "%"); break;
        case 6: td_cat(val, td3_sync_name(cfg->sync_mode)); break;
        case 7: td_cat(val, "CH "); td_int(cfg->midi_ch + 1, num); td_cat(val, num); break;
        case 8: td_cat(val, cfg->midi_out ? "ON" : "OFF"); break;
        case 9: td_cat(val, td3_scale_name(cfg->rand_scale)); break;
        case 10: td_cat(val, cfg->ble_off ? "OFF" : (plat_ble_connected() ? "CONNECTED" : "READY")); break;
        default: break;
        }
        cv_text(226 - text_w(&FONT_XS, val), ry + 2, &FONT_XS, val, sel ? C_WHITE : C_TD_CHAR);
    }

    td_bar(4, 91, 232, 12, "SEL+HOME:RAVE  SEL+GLO:SIMON  SEL+PLAY:DROP", C_TD_CHAR, C_TD_BG);
    td_bar(4, 106, 232, 13, "SELECT:SCROLL  K1:CHANGE  SAVE:FLASH", C_TD_INK, C_TD_BG);
    cv_blit(0, 120);
}

/* ================= VIEW 4: FULL-SCREEN ACID RAVE MODE (SEL + HOME) ================= */
static void draw_rave_bg_rays(int32_t cx, int32_t cy, int32_t r,
                              const td3_ui_t *u, const td3_settings_t *cfg,
                              const td3_seq_t *seq, const td3_meter_t *meter, uint32_t now_ms)
{
    int32_t env_px = meter ? (int32_t)(meter->env_level * 22.0f) : 0;
    int32_t beat_px = (seq && seq->beat_led > 0u) ? (int32_t)(seq->beat_led * 2u) : 0;
    uint16_t ring_col = (cfg->dist_on && meter->clip_flash) ? C_TD_LED_ON
                      : (cfg->dist_on ? C_TD_ACC_ORG : C_TD_BG_DARK);

    /* 8 slowly rotating Acid House sunburst rays behind the giant Smiley! */
    uint32_t spin = (now_ms / (cfg->dist_on ? 120u : 240u)) & 15u;
    int32_t ray_len = r + 18 + env_px + beat_px + (u->aftertouch / 5);
    for (int s = 0; s < 8; s++) {
        uint32_t ai = (uint32_t)((s * 2 + (int)spin) & 15);
        int32_t x0 = cx + (SIN16[ai] * (r + 3)) / 256;
        int32_t y0 = cy - (COS16[ai] * (r + 3)) / 256;
        int32_t x1 = cx + (SIN16[ai] * ray_len) / 256;
        int32_t y1 = cy - (COS16[ai] * ray_len) / 256;
        td_thick_line(x0, y0, x1, y1, ring_col);
    }

    /* Two pulsing echo halo rings */
    int32_t r1 = r + 7 + (env_px / 2) + (beat_px / 2);
    int32_t r2 = r + 18 + env_px + beat_px;
    td_ring(cx, cy, r1, r1 - 2, ring_col);
    if (r2 < 116)
        td_ring(cx, cy, r2, r2 - 1, cfg->dist_on ? C_TD_ACC_ORG : C_TD_BG_HI);
}

static void draw_rave_view(const td3_ui_t *u, const td3_settings_t *cfg,
                           const td3_seq_t *seq, const td3_meter_t *meter, uint32_t now_ms)
{
    char buf[24], num[12];
    const int32_t scx = 120;
    const int32_t scy = 108;             /* Centered nicely above bottom scope ribbon! */
    const int32_t sr  = 64 + (seq->beat_led > 3u ? 2 : 0) + (meter->accent_active ? 2 : 0);

    /* Top half (y = 0..119) */
    cv_begin(240, 120, C_TD_BG);
    draw_rave_bg_rays(scx, scy, sr, u, cfg, seq, meter, now_ms);
    td_draw_smiley_live(scx, scy, sr, u, cfg, seq, meter, now_ms, 1, 1);

    /* Compact sleek header overlay (y = 2..19) */
    td_draw_logo(5, 5, 1);
    td_bar(52, 4, 22, 13, "AM", C_TD_INK, C_TD_BG);
    if (u->riser_active) {
        td_bar(78, 3, 158, 15, "", C_TD_INK, C_TD_BG);
        int32_t rw = (int32_t)(u->riser_pct * 154u / 100u);
        if (rw > 0) cv_rect(80, 5, rw, 11, C_TD_LED_ON);
        td_text_cx(78, 4, 158, &FONT_XS, "ACID DROP RISER!", C_WHITE);
    } else if (now_ms < u->toast_until) {
        td_bar(78, 3, 158, 15, "", C_TD_INK, C_TD_BG);
        int32_t x = cv_text(84, 4, &FONT_XS, u->toast_a, C_TD_BG);
        cv_text(x + 6, 4, &FONT_XS, u->toast_b, C_WHITE);
    } else {
        td3_pat_label(seq->cur_pat, buf);
        td_bar(78, 3, 44, 15, buf, C_TD_CHAR, C_TD_BG);
        td_int((int32_t)(cfg->bpm_x10 / 10u), buf);
        td_cat(buf, " BPM");
        cv_text(126, 4, &FONT_XS, buf, C_TD_INK);
        td_note(meter->current_note, num);
        td_bar(186, 3, 34, 15, num, meter->accent_active ? C_TD_ACC_ORG : C_TD_CHAR,
               meter->accent_active ? C_WHITE : C_TD_BG);
        td_led(229, 10, 4, seq->playing, seq->bar_led ? C_TD_LED_ON : C_TD_LED_GRN);
    }
    cv_blit(0, 0);

    /* Bottom half (y = 120..239 => Smiley cy shifted by -120 => -12!) */
    cv_begin(240, 120, C_TD_BG);
    draw_rave_bg_rays(scx, scy - 120, sr, u, cfg, seq, meter, now_ms);
    td_draw_smiley_live(scx, scy - 120, sr, u, cfg, seq, meter, now_ms, 1, 1);

    /* Live Oscilloscope ribbon right below Smiley's chin (local y = 73..102) */
    td_draw_scope(6, 73, 228, 30, meter, cfg->dist_on);
    td_bar(4, 106, 232, 12, "HOME:PANEL  KEYS:PLAY  K1-4:VCF  ARP:RAND", C_TD_INK, C_TD_BG);
    cv_blit(0, 120);
}

/* ================= VIEW 5: ACID SIMON 303 MEMORY GAME (SEL + GLO) ================= */
static void draw_simon_view(const td3_ui_t *u, const td3_settings_t *cfg,
                            const td3_seq_t *seq, const td3_meter_t *meter, uint32_t now_ms)
{
    static const char *const PAD_LBL[8] = {"C", "D", "Eb", "F", "G", "Ab", "Bb", "C'"};
    char buf[32], num[12];

    /* Top half (y = 0..119): Header + Acid Smiley Referee + Status Banner */
    cv_begin(240, 120, C_TD_BG);

    td_bar(4, 4, 104, 15, "ACID SIMON 303", C_TD_INK, C_TD_BG);
    buf[0] = 0; td_cat(buf, "RD "); td_int(u->simon_score + 1, num); td_cat(buf, num);
    td_bar(112, 4, 54, 15, buf, C_TD_CHAR, C_TD_BG);
    buf[0] = 0; td_cat(buf, "HI "); td_int(u->simon_best, num); td_cat(buf, num);
    td_bar(170, 4, 52, 15, buf, C_TD_CHAR, C_TD_BG);
    td_led(230, 11, 4, u->simon_lit < 8u || u->simon_state == TD3_SIMON_WIN,
           u->simon_state == TD3_SIMON_WIN ? C_TD_LED_GRN : C_TD_LED_ON);
    td_hline(4, 22, 232, C_TD_INK);

    /* Expressive Acid Smiley Referee centered at (120, 60) radius 27! */
    td_draw_smiley_live(120, 60, 27, u, cfg, seq, meter, now_ms, 0, 1);

    /* Status callout banner (y = 97..114) */
    buf[0] = 0;
    uint16_t sbg = C_TD_CHAR, sfg = C_TD_BG;
    if (now_ms < u->toast_until) {
        td_cat(buf, u->toast_a);
        if (u->toast_b[0]) { td_cat(buf, " "); td_cat(buf, u->toast_b); }
        sbg = C_TD_INK; sfg = C_WHITE;
    } else if (u->simon_state == TD3_SIMON_WATCH) {
        td_cat(buf, "WATCH THE 303 LINE...");
    } else if (u->simon_state == TD3_SIMON_PLAY) {
        td_cat(buf, "YOUR TURN!  ");
        td_int(u->simon_pos, num); td_cat(buf, num);
        td_cat(buf, " / ");
        td_int(u->simon_len, num); td_cat(buf, num);
        sbg = C_TD_INK; sfg = C_TD_BG;
    } else if (u->simon_state == TD3_SIMON_WIN) {
        td_cat(buf, "PURE ACID!  LEVEL UP!");
        sbg = C_TD_ACC_ORG; sfg = C_WHITE;
    } else {
        td_cat(buf, "MELTED!  PLAY OR KEY:RETRY");
        sbg = C_TD_LED_ON; sfg = C_WHITE;
    }
    td_bar(12, 97, 216, 17, buf, sbg, sfg);
    cv_blit(0, 0);

    /* Bottom half (y = 120..239): Progress Pips + 8 Big Light-Up Acid Piano Pads! */
    cv_begin(240, 120, C_TD_BG);

    /* Sequence progress pips (local y = 4..12) */
    {
        uint32_t n = u->simon_len;
        int32_t pw = 11, gap = 2;
        int32_t total = (int32_t)n * (pw + gap) - gap;
        int32_t px0 = (240 - total) / 2;
        for (uint32_t i = 0; i < n; i++) {
            uint16_t pc = C_TD_BG_DARK;
            if (u->simon_state == TD3_SIMON_WIN)
                pc = C_TD_LED_GRN;
            else if (u->simon_state == TD3_SIMON_WATCH)
                pc = (i < u->simon_pos) ? C_TD_CHAR : (i == u->simon_pos && u->simon_lit < 8u ? C_TD_LED_ON : C_TD_BG_DARK);
            else if (u->simon_state == TD3_SIMON_PLAY)
                pc = (i < u->simon_pos) ? C_TD_LED_GRN : (i == u->simon_pos ? C_TD_INK : C_TD_BG_DARK);
            else
                pc = (i < u->simon_pos) ? C_TD_CHAR : C_TD_LED_ON;
            cv_rect(px0 + (int32_t)i * (pw + gap), 4, pw, 8, C_TD_INK);
            cv_rect(px0 + (int32_t)i * (pw + gap) + 1, 5, pw - 2, 6, pc);
        }
    }

    /* 8 Big Tactile Silver/Acid Pads matching the FM-1's first 8 white keys! */
    for (int i = 0; i < 8; i++) {
        int32_t px = 9 + i * 28;
        int lit = (u->simon_lit == (uint8_t)i);
        td_led(px + 13, 22, 3, lit, C_TD_LED_ON);

        uint16_t bg = lit ? C_TD_LED_ON : C_TD_SILV;
        uint16_t fg = lit ? C_WHITE : C_TD_INK;
        cv_rect(px, 31, 26, 66, C_TD_INK);
        cv_rect(px + 1, 32, 24, 64, bg);
        if (!lit)
            td_hline(px + 1, 32, 24, C_TD_SILV_HI);

        /* Bold note name + key number 1..8 */
        td_text_cx(px, 48, 26, &FONT_XS, PAD_LBL[i], fg);
        td_int(i + 1, num);
        td_bar(px + 4, 74, 18, 16, num, lit ? C_TD_INK : C_TD_CHAR, lit ? C_TD_BG : C_TD_BG);
    }

    td_bar(4, 105, 232, 13, "KEYS 1-8:PLAY  SAVE:TO PAT  HOME:EXIT", C_TD_INK, C_TD_BG);
    cv_blit(0, 120);
}

/* ================= Public UI API ================= */
void td3_ui_init(td3_ui_t *u)
{
    uint8_t *p = (uint8_t *)u;
    for (uint32_t i = 0; i < sizeof(*u); i++) p[i] = 0u;
    u->view = TD3_VIEW_MAIN;
    u->dirty_mask = 3u;
    u->active_knob = 0xFFu;
    u->simon_lit = 0xFFu;
    u->next_blink_ms = 3200u;
}

void td3_ui_toast(td3_ui_t *u, const char *a, const char *b, uint32_t now_ms)
{
    uint32_t i;
    for (i = 0; i < 21u && a && a[i]; i++) u->toast_a[i] = a[i];
    u->toast_a[i] = 0;
    for (i = 0; i < 21u && b && b[i]; i++) u->toast_b[i] = b[i];
    u->toast_b[i] = 0;
    u->toast_until = now_ms + 1100u;
    u->dirty_mask |= 1u;
}

void td3_ui_gaze(td3_ui_t *u, int16_t tx, int16_t ty, uint32_t now_ms)
{
    if (tx < -100) tx = -100;
    if (tx > 100) tx = 100;
    if (ty < -100) ty = -100;
    if (ty > 100) ty = 100;
    u->eye_tx = tx;
    u->eye_ty = ty;
    u->gaze_until = now_ms + 1200u;
    u->last_input_ms = now_ms;
}

void td3_ui_expr(td3_ui_t *u, uint8_t expr, uint32_t dur_ms, uint32_t now_ms)
{
    u->expr_override = expr;
    u->expr_until = now_ms + dur_ms;
    u->last_input_ms = now_ms;
    u->dirty_mask = 3u;
}

void td3_ui_spark(td3_ui_t *u, uint32_t dur_ms, uint32_t now_ms)
{
    u->spark_until = now_ms + dur_ms;
    u->dirty_mask |= 2u;
}

void td3_ui_led_fx(td3_ui_t *u, uint8_t mode, uint32_t dur_ms, uint32_t now_ms)
{
    u->fx_led_mode = mode;
    u->fx_led_start = now_ms;
    u->fx_led_until = now_ms + dur_ms;
}

void td3_ui_draw(td3_ui_t *u, const td3_settings_t *cfg, const td3_bank_t *bank,
                 const td3_seq_t *seq, const td3_meter_t *meter, uint32_t now_ms)
{
    if (!u->dirty_mask)
        return;
    if (u->boot_until && now_ms < u->boot_until) {
        draw_boot_anim(u, now_ms);
        u->dirty_mask = 0u;
        return;
    }
    switch (u->view) {
    case TD3_VIEW_MAIN:
        if (u->dirty_mask & 1u) draw_main_top(u, cfg, seq, meter, now_ms);
        if (u->dirty_mask & 2u) draw_main_bottom(u, cfg, bank, seq, meter, now_ms);
        break;
    case TD3_VIEW_DIST:
        draw_dist_view(u, cfg, seq, meter, now_ms);
        break;
    case TD3_VIEW_SEQ:
        draw_seq_view(u, cfg, bank, seq, now_ms);
        break;
    case TD3_VIEW_GLO:
        draw_glo_view(u, cfg, bank, seq);
        break;
    case TD3_VIEW_RAVE:
        draw_rave_view(u, cfg, seq, meter, now_ms);
        break;
    case TD3_VIEW_SIMON:
        draw_simon_view(u, cfg, seq, meter, now_ms);
        break;
    default:
        draw_main_top(u, cfg, seq, meter, now_ms);
        draw_main_bottom(u, cfg, bank, seq, meter, now_ms);
        break;
    }
    u->dirty_mask = 0u;
}
