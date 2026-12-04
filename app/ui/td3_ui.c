/* SPDX-License-Identifier: MPL-2.0
 * Behringer TD-3-AM (Yellow Acid Edition) Authentic 240x240 UI Renderer.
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
    int32_t ri2 = r_in * r_in;
    for (dy = -r_out; dy <= r_out; dy++) {
        for (dx = -r_out; dx <= r_out; dx++) {
            int32_t d2 = dx * dx + dy * dy;
            if (d2 <= ro2 && d2 >= ri2)
                cv_pset(cx + dx, cy + dy, c);
        }
    }
}

/* Thick line (2px crisp pointer / smile stroke) */
static void td_thick_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)
{
    cv_line(x0, y0, x1, y1, c);
    cv_line(x0 + 1, y0, x1 + 1, y1, c);
    cv_line(x0, y0 + 1, x1, y1 + 1, c);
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
/* Draws bold angular "TD-3" vector badge just like top-left of Behringer TD-3-AM faceplate! */
static void td_draw_logo(int32_t x, int32_t y, int32_t sc)
{
    /* 'T' (width 11*sc, height 10*sc) */
    cv_rect(x, y, 11 * sc, 2 * sc, C_TD_INK);
    cv_rect(x + 4 * sc, y + 2 * sc, 3 * sc, 8 * sc, C_TD_INK);

    /* 'D' (chamfered right corners, Behringer style) */
    int32_t dx = x + 13 * sc;
    cv_rect(dx, y, 9 * sc, 2 * sc, C_TD_INK);
    cv_rect(dx, y + 8 * sc, 9 * sc, 2 * sc, C_TD_INK);
    cv_rect(dx, y, 3 * sc, 10 * sc, C_TD_INK);
    cv_rect(dx + 8 * sc, y + 2 * sc, 3 * sc, 6 * sc, C_TD_INK);

    /* '-' dash */
    int32_t mx = dx + 13 * sc;
    cv_rect(mx, y + 4 * sc, 5 * sc, 2 * sc, C_TD_INK);

    /* '3' (bold square-cornered 303-heritage numeral) */
    int32_t tx = mx + 7 * sc;
    cv_rect(tx, y, 10 * sc, 2 * sc, C_TD_INK);
    cv_rect(tx + 2 * sc, y + 4 * sc, 8 * sc, 2 * sc, C_TD_INK);
    cv_rect(tx, y + 8 * sc, 10 * sc, 2 * sc, C_TD_INK);
    cv_rect(tx + 8 * sc, y + 1 * sc, 3 * sc, 8 * sc, C_TD_INK);
}

/* ================= Iconic Acid Smiley Face (Behringer TD-3-AM Centerpiece!) ================= */
/* Drawn in crisp black ink right on the Acid Yellow panel, matching the TD-3-AM photo!
 * pulse: 0 = normal, 1 = accent/distortion energized eyes/grin gleam! */
static void td_draw_smiley(int32_t cx, int32_t cy, int32_t r, int pulse)
{
    int32_t dx, dy;
    /* Outer bold black ring (thickness scaled with r) */
    int32_t thick = r >= 26 ? 3 : 2;
    td_ring(cx, cy, r, r - thick, C_TD_INK);

    /* Two classic bold vertical oval eyes (matching Behringer TD-3-AM Acid Smiley!) */
    int32_t ex = r * 30 / 100;
    int32_t ey = cy - r * 22 / 100;
    int32_t ew = r >= 26 ? 5 : 3;
    int32_t eh = r * 34 / 100;
    if (eh < 5) eh = 5;
    /* Rounded vertical capsules for left & right eyes */
    cv_rect(cx - ex - ew / 2, ey - eh / 2 + 1, ew, eh - 2, C_TD_INK);
    cv_rect(cx - ex - ew / 2 + 1, ey - eh / 2, ew - 2, eh, C_TD_INK);
    cv_rect(cx + ex - ew / 2, ey - eh / 2 + 1, ew, eh - 2, C_TD_INK);
    cv_rect(cx + ex - ew / 2 + 1, ey - eh / 2, ew - 2, eh, C_TD_INK);
    /* Subtle glint pixel in eyes when accent/distortion hits! */
    if (pulse && r >= 16) {
        cv_pset(cx - ex, ey - eh / 2 + 1, C_TD_BG);
        cv_pset(cx + ex, ey - eh / 2 + 1, C_TD_BG);
    }

    /* Classic wide Acid House curved smile arc + bold upturned corner cheek ticks! */
    int32_t mr = r * 62 / 100;           /* Smile arc radius */
    int32_t m_thick = r >= 26 ? 3 : 2;
    int32_t mr_out2 = mr * mr;
    int32_t mr_in2 = (mr - m_thick) * (mr - m_thick);
    int32_t y_min = r * 6 / 100;         /* Start smile slightly below horizontal midline */
    for (dy = y_min; dy <= mr; dy++) {
        for (dx = -mr; dx <= mr; dx++) {
            int32_t d2 = dx * dx + dy * dy;
            if (d2 <= mr_out2 && d2 >= mr_in2)
                cv_pset(cx + dx, cy + dy, C_TD_INK);
        }
    }
    /* Cheek dimple corner strokes at left & right tips of smile (signature TD-3 smiley!) */
    int32_t tip_x = (mr * 92) / 100;
    int32_t tip_y = cy + y_min;
    int32_t tick = r >= 26 ? 5 : 3;
    td_thick_line(cx - tip_x - tick, tip_y + tick / 2, cx - tip_x + tick / 2, tip_y - tick / 2, C_TD_INK);
    td_thick_line(cx + tip_x + tick, tip_y + tick / 2, cx + tip_x - tick / 2, tip_y - tick / 2, C_TD_INK);
}

/* ================= Authentic Brushed-Silver Behringer TD-3 Rotary Knob ================= */
/* Precomputed unit circle (sin, cos * 256) for 11 radial dial ticks (-135 deg .. +135 deg)
 * and smooth 32-step pointer angles so knob rendering uses zero floats! */
static const int16_t DIAL_SIN[33] = {
    -181, -199, -215, -229, -240, -248, -254, -256,
    -255, -251, -244, -234, -222, -207, -190, -170,
    -149, -126, -101,  -75,  -48,  -20,    8,   36,
      64,   91,  117,  141,  163,  183,  201,  217, 181
};
/* Actually let's use exact 270-deg sweep lookup table: angle from -135 deg (7:30) clockwise to +135 deg (4:30)!
 * Screen coords: x = cx + r * sin(a), y = cy - r * cos(a).
 * a = -135 deg: sin = -0.707 (-181), cos = -0.707 (-181) => (-x, +y) = bottom-left!
 * a =    0 deg: sin =  0.000 (   0), cos = +1.000 (+256) => ( 0, -y) = straight up (12 o'clock)!
 * a = +135 deg: sin = +0.707 (+181), cos = -0.707 (-181) => (+x, +y) = bottom-right! */
static void knob_sincos(int32_t val_0_1000, int32_t *sx_256, int32_t *cy_256)
{
    /* Exact 25-point LUT from -135 deg to +135 deg (11.25 deg/step), linearly interpolated! */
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
    (void)DIAL_SIN;
}

static void td_draw_knob(int32_t cx, int32_t cy, int32_t r, int32_t val_0_1000,
                         const char *label, int active)
{
    int32_t t, sx, cs;

    /* 1. Radial black tick marks around the 270-degree dial (just like Behringer TD-3!) */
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

    /* 2. Active turn halo (crisp red/white ring when user just tweaked this knob) */
    if (active)
        td_ring(cx, cy, r + 2, r + 1, C_TD_LED_ON);

    /* 3. Drop shadow + serrated dark charcoal rubber skirt */
    td_fill_circle(cx + 1, cy + 1, r, C_TD_BG_DARK);
    td_fill_circle(cx, cy, r, C_TD_SILV_DK);

    /* 4. Brushed metallic aluminum cap with 3D top-left bevel & bottom-right shadow */
    int32_t cap = r - 3;
    if (cap < 5) cap = 5;
    td_fill_circle(cx, cy, cap, C_TD_SILV_MID);
    td_fill_circle(cx, cy, cap - 1, C_TD_SILV);
    /* Top-left specular aluminum rim */
    td_ring(cx - 1, cy - 1, cap - 2, cap - 3, C_TD_SILV_HI);

    /* 5. Crisp dark pointer line from inner cap to outer skirt */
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

/* ================= Authentic Behringer TD-3 Horizontal Slide Switches ================= */
/* Draws the WAVEFORM switch (Sawtooth icon | [slider] | Square icon) */
static void td_draw_wave_switch(int32_t x, int32_t y, uint8_t is_square)
{
    /* Sawtooth mini icon on left (10x8) */
    int32_t ix = x + 3, iy = y + 2;
    cv_line(ix,     iy + 7, ix + 4, iy + 1, C_TD_INK);
    cv_line(ix + 4, iy + 1, ix + 4, iy + 7, C_TD_INK);
    cv_line(ix + 4, iy + 7, ix + 9, iy + 1, C_TD_INK);
    cv_line(ix + 9, iy + 1, ix + 9, iy + 7, C_TD_INK);

    /* Recessed black slide switch track */
    int32_t sx = x + 16, sw = 24, sh = 11;
    cv_rect(sx, y, sw, sh, C_TD_INK);
    cv_rect(sx + 1, y + 1, sw - 2, sh - 2, C_TD_CHAR2);
    /* Ridged movable thumb tab */
    int32_t tx = is_square ? (sx + sw - 11) : (sx + 2);
    cv_rect(tx, y + 1, 9, sh - 2, C_TD_INK);
    td_vline(tx + 2, y + 2, sh - 4, C_TD_SILV_MID);
    td_vline(tx + 4, y + 2, sh - 4, C_TD_SILV_MID);
    td_vline(tx + 6, y + 2, sh - 4, C_TD_SILV_MID);

    /* Square wave mini icon on right (10x8) */
    int32_t qx = sx + sw + 3, qy = y + 2;
    td_vline(qx,     qy + 1, 6, C_TD_INK);
    td_hline(qx,     qy + 1, 5, C_TD_INK);
    td_vline(qx + 4, qy + 1, 6, C_TD_INK);
    td_hline(qx + 4, qy + 6, 5, C_TD_INK);
    td_vline(qx + 8, qy + 1, 6, C_TD_INK);
}

/* Draws the DISTORTION OFF / ON slide switch */
static void td_draw_dist_switch(int32_t x, int32_t y, uint8_t is_on)
{
    int32_t sw = 24, sh = 11;
    cv_rect(x, y, sw, sh, C_TD_INK);
    cv_rect(x + 1, y + 1, sw - 2, sh - 2, is_on ? C_TD_ACC_ORG : C_TD_CHAR2);
    int32_t tx = is_on ? (x + sw - 11) : (x + 2);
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
    /* 16 steps across 240px: x = 4 + s * 14.5 -> 8px margin: use 14px pitch (16*14=224, x0=8) */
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

        /* 1. Red hardware LED above every step button! */
        int led_on = is_play || (is_cur && !seq->playing) || (in_len && !is_rest && is_acc && !seq->playing);
        uint16_t led_col = is_play ? C_TD_LED_ON : (is_cur ? C_WHITE : C_TD_LED_ON);
        td_led(sx + 6, y0 + 4, 2, led_on, led_col);

        /* 2. Authentic silver rectangular TD-3 step keycap (12 x 26) */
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
        /* Top bevel highlight on silver buttons */
        if (in_len && !is_cur && !is_play && !is_rest)
            td_hline(sx + 1, by + 1, 10, C_TD_SILV_HI);

        /* 3. Inside keycap: pitch height bar + Accent / Slide / Tie visual markers! */
        if (in_len && !is_rest) {
            /* Pitch indicator bar (relative to C1..C4: 24..60) */
            int32_t norm = ((int32_t)st->note - 24) * 14 / 36;
            if (norm < 1) norm = 1;
            if (norm > 14) norm = 14;
            uint16_t bar_col = is_play ? C_TD_BG : (is_cur ? C_TD_BG : (is_acc ? C_TD_ACC_ORG : C_TD_INK));
            if (is_tie) {
                /* Horizontal tie dash */
                cv_rect(sx + 2, by + 12, 8, 2, bar_col);
            } else {
                cv_rect(sx + 3, by + 19 - norm, 6, norm, bar_col);
            }
            /* Accent cap dot at top of button */
            if (is_acc)
                cv_rect(sx + 2, by + 2, 8, 2, is_play ? C_WHITE : C_TD_LED_ON);
            /* Slide bridge arrow into next step! */
            if (is_sld) {
                cv_rect(sx + 6, by + bh - 4, 8, 2, C_TD_INK);
                cv_rect(sx + 7, by + bh - 3, 6, 1, C_TD_BG);
            }
        } else if (in_len && is_rest) {
            /* Subtle center dot for Rest */
            cv_rect(sx + 5, by + 11, 2, 2, C_TD_SILV_DK);
        }

        /* Beat group divider marks (1, 5, 9, 13) */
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
    /* Centerline & quarter grid */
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

/* ================= Custom Yellow TD-3-AM Boot Splash ================= */
void td3_ui_draw_splash(void)
{
    /* Draw in two 120px bands so APP_CANVAS_PX = 240*120 fits with zero cuts! */
    /* Top half: y = 0..119 */
    cv_begin(240, 120, C_TD_BG);
    td_frame(4, 4, 232, 116, C_TD_INK);
    td_frame(6, 6, 228, 114, C_TD_INK);
    /* Erase bottom borders of top half so frame continues seamlessly into bottom half */
    cv_rect(5, 118, 230, 2, C_TD_BG);
    td_vline(4, 118, 2, C_TD_INK);
    td_vline(6, 118, 2, C_TD_INK);
    td_vline(233, 118, 2, C_TD_INK);
    td_vline(235, 118, 2, C_TD_INK);

    /* Giant Behringer TD-3 geometric logo + AM badge */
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

    /* Big iconic Acid Smiley centered with red TEMPO LED directly above it! */
    td_led(120, 12, 4, 1, C_TD_LED_ON);
    td_draw_smiley(120, 58, 34, 1);

    td_bar(26, 98, 188, 13, "M-VAVE FM-1  CUSTOM FIRMWARE", C_TD_CHAR, C_TD_BG);
    cv_blit(0, 120);
    lcd_sync();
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

    /* Toast message OR Pattern + BPM + Live Note readout */
    if (now_ms < u->toast_until) {
        td_bar(78, 3, 158, 15, "", C_TD_INK, C_TD_BG);
        int32_t x = cv_text(84, 4, &FONT_XS, u->toast_a, C_TD_BG);
        cv_text(x + 6, 4, &FONT_XS, u->toast_b, C_WHITE);
    } else {
        /* Pattern badge (shows queued pattern flashing if switching!) */
        td3_pat_label(seq->cur_pat, buf);
        if (seq->chain_ab) td_cat(buf, "+");
        td_bar(78, 3, 44, 15, buf, C_TD_CHAR, C_TD_BG);

        /* Tempo BPM */
        td_int((int32_t)(cfg->bpm_x10 / 10u), buf);
        td_cat(buf, seq->ext_clock_active ? " EXT" : " BPM");
        cv_text(126, 4, &FONT_XS, buf, C_TD_INK);

        /* Current live note + Play LED */
        td_note(meter->current_note, num);
        td_bar(186, 3, 34, 15, num, meter->accent_active ? C_TD_ACC_ORG : C_TD_CHAR,
               meter->accent_active ? C_WHITE : C_TD_BG);
        td_led(229, 10, 4, seq->playing, seq->bar_led ? C_TD_LED_ON : C_TD_LED_GRN);
    }
    td_hline(4, 21, 232, C_TD_INK);

    /* Upper Knob Deck (y=22..95): The 4 live Acid VCF/ENV knobs mapped to K1..K4! */
    td_draw_knob( 30, 58, 16, (int32_t)cfg->cutoff,    "CUTOFF", active_k == 0);
    td_draw_knob( 90, 58, 16, (int32_t)cfg->resonance, "RESO",   active_k == 1);
    td_draw_knob(150, 58, 16, (int32_t)cfg->env_mod,   "ENVMOD", active_k == 2);
    td_draw_knob(210, 58, 16, (int32_t)cfg->decay,     "DECAY",  active_k == 3);

    /* Crisp mini percentage readouts under the 4 knobs */
    static const int32_t KX[4] = {30, 90, 150, 210};
    uint16_t kvals[4] = {cfg->cutoff, cfg->resonance, cfg->env_mod, cfg->decay};
    for (int i = 0; i < 4; i++) {
        td_int((int32_t)(kvals[i] / 10u), buf);
        td_cat(buf, "%");
        td_text_cx(KX[i] - 20, 81, 40, &FONT_T, buf, (active_k == i) ? C_TD_LED_ON : C_TD_CHAR);
    }

    /* Section divider into middle iconic TD-3 panel (y=96..119 continues seamlessly to bottom half!) */
    td_hline(4, 96, 232, C_TD_INK);

    /* Top headers of the 4 middle panel boxes (matching TD-3-AM photo!) */
    /* Box 1: WAVEFORM (x=4..70) */
    td_frame(4, 99, 65, 13, C_TD_INK);
    td_text_cx(4, 99, 65, &FONT_T, "WAVEFORM", C_TD_INK);
    td_vline(71, 97, 23, C_TD_INK);

    /* Box 2: ACCENT (x=74..132) */
    td_frame(74, 99, 57, 13, C_TD_INK);
    td_text_cx(74, 99, 57, &FONT_T, "ACCENT", C_TD_INK);
    td_vline(133, 97, 23, C_TD_INK);

    /* Box 3: Red TEMPO LED directly above the Iconic Acid Smiley (x=136..184) */
    td_led(160, 107, 4, seq->beat_led > 0u, C_TD_LED_ON);
    td_vline(186, 97, 23, C_TD_INK);

    /* Box 4: DISTORTION (x=189..236) */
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

    /* Continuation of middle panel (screen y = 120..169 => local y = 0..49) */
    td_vline(71, 0, 50, C_TD_INK);
    td_vline(133, 0, 50, C_TD_INK);
    td_vline(186, 0, 50, C_TD_INK);

    /* Box 1 content: WAVEFORM slide switch + TUNE readout */
    td_draw_wave_switch(7, 6, cfg->waveform);
    cv_text(6, 23, &FONT_T, cfg->waveform ? "SQUARE" : "SAWTOOTH", C_TD_INK);
    buf[0] = 0;
    td_cat(buf, "TUNE ");
    if (cfg->tune > 0) td_cat(buf, "+");
    td_int(cfg->tune, t2);
    td_cat(buf, t2);
    cv_text(6, 36, &FONT_T, buf, C_TD_CHAR);

    /* Box 2 content: ACCENT silver knob (controlled by ALGO encoder!) + live C13 level */
    td_draw_knob(103, 21, 14, (int32_t)cfg->accent, "", active_k == 4);
    td_int((int32_t)(cfg->accent / 10u), buf);
    td_cat(buf, "%");
    td_text_cx(76, 38, 54, &FONT_T, buf, (active_k == 4) ? C_TD_LED_ON : C_TD_INK);

    /* Box 3 content: THE ICONIC ACID SMILEY (centered at x=160, local y=24 => screen y=144!) */
    int smiley_pulse = (meter->accent_active || (cfg->dist_on && meter->clip_flash));
    td_draw_smiley(160, 23, 21, smiley_pulse);

    /* Box 4 content: DISTORTION OFF/ON slide switch + red LED + mini drive bar */
    td_led(212, 6, 3, cfg->dist_on, C_TD_LED_ON);
    td_draw_dist_switch(200, 14, cfg->dist_on);
    td_text_cx(189, 28, 47, &FONT_T, cfg->dist_on ? "ON" : "OFF", cfg->dist_on ? C_TD_LED_ON : C_TD_CHAR);
    /* Mini distortion drive meter bar */
    cv_rect(192, 41, 41, 5, C_TD_INK);
    cv_rect(193, 42, (int32_t)(cfg->dist_drive * 39u / 1000u), 3, cfg->dist_on ? C_TD_LED_ON : C_TD_SILV_MID);

    /* Divider into Bottom 16-Step Sequencer Deck (local y=52..119 => screen y=172..239) */
    td_hline(4, 51, 232, C_TD_INK);

    /* Authentic TD-3 dark charcoal mode header bar above step buttons */
    buf[0] = 0;
    td_cat(buf, td3_mode_name(seq->mode));
    if (seq->live_rec_armed) td_cat(buf, " [REC]");
    td_bar(4, 54, 108, 13, buf, seq->live_rec_armed ? C_TD_LED_ON : C_TD_CHAR,
           seq->live_rec_armed ? C_WHITE : C_TD_BG);

    /* Right side header: Length / Triplet / Transpose / Dirty */
    buf[0] = 0;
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

    /* 16 Silver Tactile Step Buttons + Red LEDs (local y=69..106) */
    td_draw_step_strip(69, pat, seq, 0);

    /* Bottom Selector Footer Bar (local y=108..119) */
    td_bar(4, 107, 232, 12, "EDIT:WAVE  ENV:DIST  ARP:RAND  SEQ:EDIT", C_TD_INK, C_TD_BG);

    cv_blit(0, 120);
}

/* ================= VIEW 1: DISTORTION & LIVE OSCILLOSCOPE (FX) ================= */
static void draw_dist_view(const td3_ui_t *u, const td3_settings_t *cfg,
                           const td3_seq_t *seq, const td3_meter_t *meter, uint32_t now_ms)
{
    char buf[28], num[12];
    int active_k = (now_ms < u->active_knob_until) ? (int)u->active_knob : -1;

    /* Top half (y=0..119): Header + 3 Big DS-1 Distortion Metallic Knobs + ON/OFF Switch */
    cv_begin(240, 120, C_TD_BG);
    td_bar(4, 4, 144, 16, "TD-3-AM  DISTORTION", C_TD_INK, C_TD_BG);
    td_led(160, 12, 4, cfg->dist_on, C_TD_LED_ON);
    td_draw_dist_switch(171, 6, cfg->dist_on);
    td_bar(201, 5, 34, 14, cfg->dist_on ? "ON" : "OFF",
           cfg->dist_on ? C_TD_LED_ON : C_TD_CHAR,
           cfg->dist_on ? C_WHITE : C_TD_BG);
    td_hline(4, 23, 232, C_TD_INK);

    /* 3 Big Iconic Behringer TD-3 Distortion Knobs: DISTORTION, TONE, LEVEL! */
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

    /* Bottom half (y=120..239): Live Post-Distortion Oscilloscope + Acid Mods Strip */
    cv_begin(240, 120, C_TD_BG);

    /* Live Oscilloscope label + live VCF cutoff Hz readout */
    cv_text(8, 0, &FONT_T, "ANALOG OUTPUT SCOPE", C_TD_INK);
    buf[0] = 0;
    td_cat(buf, "VCF ");
    td_int((int32_t)meter->cutoff_hz, num);
    td_cat(buf, num);
    td_cat(buf, " HZ");
    cv_text(232 - text_w(&FONT_T, buf), 0, &FONT_T, buf, C_TD_CHAR);

    td_draw_scope(6, 14, 228, 56, meter, cfg->dist_on);

    /* Optional Acid Circuit Mods (K4: Sub-Osc, EDIT: Pre-OD, LFO: Accent Sweep Boost) */
    td_bar(6, 75, 228, 12, "ACID CIRCUIT MODS  (STOCK = ALL OFF)", C_TD_CHAR, C_TD_BG);

    /* 3 tactile mod badges */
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

    /* Top Half (y=0..119): TD-3 PITCH MODE / TIME MODE Panel + Active Step Inspector */
    cv_begin(240, 120, C_TD_BG);

    /* Mode pill bar (exact TD-3 PITCH MODE / TIME MODE / STEP GRID aesthetic!) */
    td_bar(4, 4, 118, 15, td3_mode_name(seq->mode),
           (seq->mode == TD3_MODE_PITCH_WR || seq->mode == TD3_MODE_TIME_WR) ? C_TD_LED_ON : C_TD_INK,
           (seq->mode == TD3_MODE_PITCH_WR || seq->mode == TD3_MODE_TIME_WR) ? C_WHITE : C_TD_BG);

    td3_pat_label(seq->cur_pat, buf);
    td_cat(buf, "  ");
    td_int(pat->length, num); td_cat(buf, num);
    td_cat(buf, pat->triplet ? "T" : "S");
    td_bar(126, 4, 72, 15, buf, C_TD_CHAR, C_TD_BG);

    /* Play LED + Beat LED */
    td_led(212, 11, 4, seq->playing, C_TD_LED_GRN);
    td_led(227, 11, 4, seq->beat_led > 0u, C_TD_LED_ON);
    td_hline(4, 22, 232, C_TD_INK);

    /* Selected Step Inspector Card (y=26..74) */
    cv_rect(6, 26, 228, 48, C_TD_INK);
    cv_rect(7, 27, 226, 46, C_TD_BG_DARK);

    /* Left: Step number + giant Note Name */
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

    /* Right: 4 authentic TD-3 step attribute indicators with red LEDs! */
    /* GATE / TIE / REST */
    const char *gate_str = is_rest ? "REST" : (is_tie ? "TIE" : "NOTE");
    td_bar(92, 31, 64, 17, gate_str, is_rest ? C_TD_SILV_MID : C_TD_CHAR,
           is_rest ? C_TD_INK : C_TD_BG);

    /* OCTAVE badge */
    int32_t oct_rel = ((int32_t)st->note / 12) - 3; /* relative to C2 = 36 (oct 3 -> 0) */
    buf[0] = 0; td_cat(buf, "OCT ");
    if (oct_rel > 0) td_cat(buf, "+");
    td_int(oct_rel, num); td_cat(buf, num);
    td_bar(162, 31, 66, 17, buf, C_TD_CHAR, C_TD_BG);

    /* ACCENT & SLIDE buttons with red LEDs just like TD-3 bottom-right panel! */
    cv_rect(92, 52, 64, 17, C_TD_INK);
    cv_rect(93, 53, 62, 15, is_acc ? C_TD_ACC_ORG : C_TD_SILV);
    td_led(101, 60, 3, is_acc, C_TD_LED_ON);
    cv_text(108, 54, &FONT_T, "ACCENT", is_acc ? C_WHITE : C_TD_INK);

    cv_rect(162, 52, 66, 17, C_TD_INK);
    cv_rect(163, 53, 64, 15, is_sld ? C_TD_CHAR : C_TD_SILV);
    td_led(171, 60, 3, is_sld, C_TD_LED_ON);
    cv_text(178, 54, &FONT_T, "SLIDE", is_sld ? C_TD_BG : C_TD_INK);

    /* Authentic TD-3 1-Octave Pitch Keyboard Strip (C..B, y=79..117) */
    {
        static const uint8_t W_PC[8] = {0, 2, 4, 5, 7, 9, 11, 12};
        static const uint8_t B_PC[5] = {1, 3, 6, 8, 10};
        static const uint8_t B_AT[5] = {0, 1, 3, 4, 5};
        int32_t pc = is_rest ? -1 : ((int32_t)st->note % 12);
        int32_t kx0 = 8, kw = 28;
        int i;
        /* White keys (silver keys with crisp TD-3 note letters C..C!) */
        static const char *const WL[8] = {"C", "D", "E", "F", "G", "A", "B", "C"};
        for (i = 0; i < 8; i++) {
            int lit = (pc == (int32_t)(W_PC[i] % 12) && i < 7);
            int32_t kx = kx0 + i * kw;
            cv_rect(kx, 80, kw - 2, 36, C_TD_INK);
            cv_rect(kx + 1, 81, kw - 4, 34, lit ? C_TD_LED_ON : C_TD_SILV);
            td_text_cx(kx, 102, kw - 2, &FONT_T, WL[i], lit ? C_WHITE : C_TD_INK);
        }
        /* Black keys overlaid */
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

    /* Bottom Half (y=120..239): 16-Step Grid + Encoder Legend */
    cv_begin(240, 120, C_TD_BG);

    /* 4 Encoder legend pills: K1..K4 */
    td_bar(  4, 4, 55, 14, "K1:NOTE", C_TD_CHAR, C_TD_BG);
    td_bar( 63, 4, 55, 14, "K2:OCT",  C_TD_CHAR, C_TD_BG);
    td_bar(122, 4, 55, 14, "K3:GATE", C_TD_CHAR, C_TD_BG);
    td_bar(181, 4, 55, 14, "K4:A/S",  C_TD_CHAR, C_TD_BG);

    /* 16-step pitch mini-timeline bar above step buttons (local y=24..54) */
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

    /* 16 Silver Tactile Step Buttons with edit cursor! */
    td_draw_step_strip(60, pat, seq, 1);

    /* Helpful TD-3 SEQ shortcut bar */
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

    /* Top Half: Header + authentic TD-3 TRACK / MODE rotary visualizers */
    cv_begin(240, 120, C_TD_BG);
    td_bar(4, 4, 152, 15, "TD-3-AM  GLOBAL & TRACK", C_TD_INK, C_TD_BG);
    /* CPU load + battery badge */
    val[0] = 0; td_cat(val, "CPU "); td_int((int32_t)plat_cpu_pct(), num); td_cat(val, num); td_cat(val, "%");
    td_bar(160, 4, 76, 15, val, C_TD_CHAR, C_TD_BG);
    td_hline(4, 22, 232, C_TD_INK);

    /* Left mini rotary: TRACK / PATTERN GROUP (I..IV) */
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

    /* Right mini rotary: MODE (PAT PLAY / TRK PLAY) + Smile icon */
    td_frame(122, 26, 112, 42, C_TD_INK);
    td_bar(124, 28, 108, 11, "SYNC / CHAIN", C_TD_CHAR, C_TD_BG);
    td_bar(126, 44, 48, 18, td3_sync_name(cfg->sync_mode), C_TD_INK, C_TD_BG);
    td_bar(178, 44, 52, 18, seq->chain_ab ? "A+B ON" : "SINGLE",
           seq->chain_ab ? C_TD_ACC_ORG : C_TD_SILV,
           seq->chain_ab ? C_WHITE : C_TD_INK);

    /* First 2 rows of scrollable settings list (y=77, 98 => exact 2px rhythm into bottom half y=0!) */
    uint32_t scroll = u->glo_cursor >= 4u ? (uint32_t)(u->glo_cursor - 3u) : 0u;
    if (scroll + 6u > GLO_NITEMS) scroll = GLO_NITEMS - 6u;

    for (uint32_t r = 0; r < 2u; r++) {
        uint32_t idx = scroll + r;
        int sel = (idx == u->glo_cursor);
        int32_t ry = 77 + (int32_t)r * 21;
        cv_rect(6, ry, 228, 19, sel ? C_TD_INK : C_TD_BG_DARK);
        cv_text(12, ry + 2, &FONT_XS, ITEMS[idx], sel ? C_TD_BG : C_TD_INK);

        /* Format item value */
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

    /* Bottom Half: Remaining 4 rows (uniform 21px rhythm: y=0, 21, 42, 63!) + footer bar */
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

    td_bar(4, 91, 232, 12, "SEL+REC:CLEAR  SEL+ARP:COPY  SEL+EDIT:PASTE", C_TD_CHAR, C_TD_BG);
    td_bar(4, 106, 232, 13, "SELECT:SCROLL  K1:CHANGE  SAVE:FLASH", C_TD_INK, C_TD_BG);
    cv_blit(0, 120);
}

/* ================= Public UI API ================= */
void td3_ui_init(td3_ui_t *u)
{
    u->view = TD3_VIEW_MAIN;
    u->glo_cursor = 0;
    u->dirty_mask = 3u;
    u->active_knob = 0xFFu;
    u->active_knob_until = 0u;
    u->toast_a[0] = 0;
    u->toast_b[0] = 0;
    u->toast_until = 0u;
    u->last_scope_seq = 0u;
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

void td3_ui_draw(td3_ui_t *u, const td3_settings_t *cfg, const td3_bank_t *bank,
                 const td3_seq_t *seq, const td3_meter_t *meter, uint32_t now_ms)
{
    if (!u->dirty_mask)
        return;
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
    default:
        draw_main_top(u, cfg, seq, meter, now_ms);
        draw_main_bottom(u, cfg, bank, seq, meter, now_ms);
        break;
    }
    u->dirty_mask = 0u;
}
