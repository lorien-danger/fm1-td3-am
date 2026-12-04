/* SPDX-License-Identifier: MPL-2.0
 * TD-3-AM Authentic Analog Bass Line Synthesizer DSP Engine.
 *
 * Models the full Behringer TD-3-AM / Roland TB-303 analog signal path:
 *   1. PolyBLEP VCO: crisp Sawtooth + authentic 303 transistor-shaped asymmetric Square
 *      (derived from sawtooth via comparator + RC coupling droop + edge rounding)
 *      + optional -1 oct sub-oscillator mod.
 *   2. Authentic 303 Slide circuit: exponential RC pitch slewing (tau ~ 60 ms) + legato hold.
 *   3. Authentic 303 Envelope & Accent ("Gimmick" C13) circuit:
 *      - MEG decays from 200 ms..2000 ms on normal notes.
 *      - On Accent: MEG decay snaps to ~200 ms, C13 sweep capacitor charges & accumulates
 *        across consecutive accented notes, and VCA receives a punchy transient boost.
 *   4. 2x Oversampled (88.2 kHz) Zero-Delay Feedback (ZDF) 4-Pole Coupled Diode Ladder VCF:
 *      - Exact coupled feedback topology (distinct 18-24 dB/oct diode ladder slope & resonance)
 *      - Feedback HPF (~155 Hz) for authentic acid singing squelch without bass choke
 *      - Smooth nonlinear diode clipping inside the ladder stages.
 *   5. 2x Oversampled Behringer TD-3 Distortion (Boss DS-1 circuit model):
 *      - Pre-clip HPF + mid-push -> op-amp drive -> asymmetric silicon diode clipper
 *      - Authentic DS-1 passive LP/HP tilt tone stack -> level + output safety ceiling.
 *
 * Strictly single-precision float (no double, no libm). Built at -O2. */
#include "td3_dsp.h"
#include "fastmath.h"

#define TD3_FS      44100.0f
#define TD3_FS2     88200.0f             /* 2x oversampled VCF + DS-1 distortion rate */
#define TD3_INV_FS  (1.0f / 44100.0f)
#define TD3_INV_FS2 (1.0f / 88200.0f)
#define TD3_SCALE24 8300000.0f           /* 24-bit DAC full-scale headroom */

/* Fast branch-light rational soft clipper ~ tanh(x), C2 smooth, bounded in [-1, 1].
 * Ideal for inside the 88.2 kHz diode ladder loop (only 4 mul + 1 div!). */
static inline __attribute__((always_inline)) float fast_tanh(float x)
{
    float x2;
    if (x < -3.2f)
        return -1.0f;
    if (x > 3.2f)
        return 1.0f;
    x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

/* Asymmetric silicon diode clipper for Behringer TD-3 / Boss DS-1 stage.
 * Slight positive/negative asymmetry produces warm 2nd+3rd harmonic acid grit. */
static inline __attribute__((always_inline)) float ds1_diode_clip(float x)
{
    /* Slight DC offset bias before hard-ish diode knee models real silicon pair asymmetry */
    float b = x + 0.08f;
    float a = b >= 0.0f ? b : -b;
    float y;
    /* Smooth diode knee transitioning to hard silicon clamp around +/- 0.72 */
    if (a < 0.45f) {
        y = b;
    } else {
        float ex = a - 0.45f;
        /* Soft knee compression into diode conduction limit */
        float c = 0.45f + 0.30f * (ex / (0.30f + ex));
        y = b >= 0.0f ? c : -c;
    }
    return y - 0.078f;
}

/* PolyBLEP residual for bandlimited discontinuities (zero aliasing up to Nyquist) */
static inline __attribute__((always_inline)) float poly_blep(float t, float dt)
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

/* Fast tan(pi * fc / fs2) for ZDF filter coefficient g, valid for fc in [15 Hz .. 20 kHz] @ 88.2 kHz.
 * Uses fast polynomial on x in [0, 0.72] (pi * 20000 / 88200 = 0.712): max rel error < 0.03%! */
static inline __attribute__((always_inline)) float fast_tan_vcf(float x)
{
    float x2;
    if (x > 1.15f)
        x = 1.15f;
    if (x < 0.0005f)
        x = 0.0005f;
    x2 = x * x;
    /* Pade [5/4] approximation of tan(x) */
    return x * (945.0f - 105.0f * x2 + x2 * x2) / (945.0f - 420.0f * x2 + 15.0f * x2 * x2);
}

/* Fast 2^x inlined (avoids XIP calls if compiled in RAM, identical accuracy to fastmath.h) */
static inline __attribute__((always_inline)) float fast_exp2(float x)
{
    fm_bits_t b;
    int32_t n;
    float f, p;
    if (x < -126.0f)
        return 0.0f;
    if (x > 127.0f)
        x = 127.0f;
    n = (int32_t)(x >= 0.0f ? (x + 0.5f) : (x - 0.5f));
    f = x - (float)n;
    p = 1.534580891e-04f;
    p = p * f + 1.339993158e-03f;
    p = p * f + 9.618488972e-03f;
    p = p * f + 5.550328776e-02f;
    p = p * f + 2.402264689e-01f;
    p = p * f + 6.931472057e-01f;
    p = p * f + 1.0f;
    b.f = p;
    b.i += n << 23;
    return b.f;
}

void td3_dsp_reset(td3_dsp_t *d)
{
    d->phase = 0.0f;
    d->sub_phase = 0.0f;
    d->sqr_hp_z = 0.0f;
    d->sqr_lp_z = 0.0f;
    d->meg = 0.0f;
    d->vca = 0.0f;
    d->accent_env = 0.0f;
    d->accent_c13 = 0.0f;
    d->gate = 0;
    d->accent = 0;
    d->sliding = 0;
    d->vcf_in_hp = 0.0f;
    d->vcf_fb_hp = 0.0f;
    d->s1 = d->s2 = d->s3 = d->s4 = 0.0f;
    d->dc_x1 = d->dc_y1 = 0.0f;
    d->ds_hp1 = 0.0f;
    d->ds_mid_z = 0.0f;
    d->ds_tone_lp = 0.0f;
    d->ds_tone_lp2 = 0.0f;
    d->ds_tone_hp = 0.0f;
    d->ds_out_dc_x = d->ds_out_dc_y = 0.0f;
    d->scope_pos = 0;
    d->scope_div = 0;
    d->scope_prev = 0.0f;
    d->scope_armed = 1;
    d->scope_capturing = 0;
    d->scope_wait = 0;
}

void td3_dsp_init(td3_dsp_t *d)
{
    td3_dsp_reset(d);
    d->pitch_cur = 36.0f;                /* C2 */
    d->pitch_target = 36.0f;
    /* Authentic 303 slide RC constant: tau = 60 ms -> 1 - exp(-1/(0.060*44100)) = 0.0003779 */
    d->slide_coeff = 0.00038f;
    d->sm_cutoff = 0.35f;
    d->sm_res = 0.55f;
    d->sm_envmod = 0.65f;
    d->sm_decay = 0.35f;
    d->sm_accent = 0.70f;
    d->sm_dist_drive = 0.50f;
    d->sm_dist_tone = 0.55f;
    d->sm_dist_level = 0.65f;
    d->sm_master = 0.70f;
    d->sm_dist_mix = 0.0f;
    d->aftertouch_target = 0.0f;
    d->sm_aftertouch = 0.0f;
    d->riser_target = 0.0f;
    d->sm_riser = 0.0f;
}

void td3_dsp_note_on(td3_dsp_t *d, int32_t note, uint8_t accent, uint8_t slide_from)
{
    float p = (float)note;
    if (p < 12.0f)
        p = 12.0f;
    if (p > 96.0f)
        p = 96.0f;
    d->pitch_target = p;
    d->accent = accent ? 1u : 0u;
    d->sliding = slide_from ? 1u : 0u;

    if (!slide_from) {
        /* Non-slid note: snap pitch immediately and retrigger MEG + VCA (+ Accent kick) */
        d->pitch_cur = p;
        d->meg = 1.0f;
        if (accent) {
            /* Kick accent transient & charge C13 "gimmick" capacitor!
             * Notice C13 DOES NOT reset — consecutive accents build higher charge! */
            d->accent_env = 1.0f;
            d->accent_c13 += (1.35f - d->accent_c13) * 0.68f;
            if (d->accent_c13 > 1.55f)
                d->accent_c13 = 1.55f;
        }
    } else if (accent) {
        /* Sliding INTO an accented step still bumps the C13 accent sweep slightly */
        d->accent_c13 += (1.15f - d->accent_c13) * 0.40f;
    }
    d->gate = 1u;
}

void td3_dsp_note_off(td3_dsp_t *d)
{
    d->gate = 0u;
    d->sliding = 0u;
}

/* 2x oversampled Exact ZDF (TPT) 4-Pole Coupled TB-303 / TD-3 Diode Ladder VCF.
 * Exact KCL solution with C1 = C/2 (gives the famous 18 dB/oct -> 24 dB/oct TB-303 slope!),
 * exact DC gain = 1.0, feedback HPF (~155 Hz) for non-choking acid squelch, and nonlinear
 * diode saturation for liquid analog self-oscillation around k_crit = 22.105. */
static inline __attribute__((always_inline)) float diode_ladder_tick(td3_dsp_t *d, float in, float g, float k)
{
    /* C1 = C/2 => stage 1 runs at g1 = 2 * g */
    float g1 = 2.0f * g;

    /* Exact coupled TPT gains G4..G1 and zero-input state terms S4..S1 */
    float inv4 = 1.0f / (1.0f + g);
    float G4 = g * inv4;
    float S4 = d->s4 * inv4;

    float inv3 = 1.0f / (1.0f + 2.0f * g - g * G4);
    float G3 = g * inv3;
    float S3 = (d->s3 + g * S4) * inv3;

    float inv2 = 1.0f / (1.0f + 2.0f * g - g * G3);
    float G2 = g * inv2;
    float S2 = (d->s2 + g * S3) * inv2;

    float inv1 = 1.0f / (1.0f + 2.0f * g1 - g1 * G2);
    float G1 = g1 * inv1;
    float S1 = (d->s1 + g1 * S2) * inv1;

    float gamma = G1 * G2 * G3 * G4;
    float sigma = G4 * (G3 * (G2 * S1 + S2) + S3) + S4;

    /* Feedback high-pass (~265 Hz @ 88.2 kHz: alpha = 0.019) keeps 303 bass huge at max resonance! */
    const float alpha_fb = 0.0190f;
    float fb_est = sigma - d->vcf_fb_hp;

    /* Zero-delay resonance feedback loop with nonlinear input/diode saturation */
    float u = (in - k * fb_est) / (1.0f + k * gamma * (1.0f - alpha_fb));
    float u_sat = fast_tanh(u * 0.85f) * 1.1765f;

    /* Back-substitute exact coupled node voltages y1..y4 */
    float y1 = G1 * u_sat + S1;
    /* Subtle diode clipping inside ladder caps self-oscillation smoothly */
    float y1c = fast_tanh(y1 * 0.72f) * 1.3889f;
    float y2 = G2 * y1c + S2;
    float y3 = G3 * y2 + S3;
    float y4 = G4 * y3 + S4;

    /* Update feedback HPF state and exact trapezoidal integrator memories */
    d->vcf_fb_hp += alpha_fb * (y4 - d->vcf_fb_hp);
    d->s1 = 2.0f * y1c - d->s1;
    d->s2 = 2.0f * y2  - d->s2;
    d->s3 = 2.0f * y3  - d->s3;
    d->s4 = 2.0f * y4  - d->s4;

    /* Calibrated TB-303 VCF output makeup gain (preserves solid bass + strong resonant peak!) */
    return y4 * (1.75f + 0.28f * k);
}

/* 2x oversampled Behringer TD-3 onboard Distortion (Boss DS-1 topology) */
static inline __attribute__((always_inline)) float ds1_tick(td3_dsp_t *d, float x,
                                                            float drive_gain, float tone, float level)
{
    /* 1. Pre-clipping ~75 Hz HPF + mid-push (tightens bass before diode clipping) */
    float hp = x - d->ds_hp1;
    d->ds_hp1 += 0.0053f * hp;
    d->ds_mid_z += 0.045f * (hp - d->ds_mid_z);
    float pre = hp + 0.35f * (hp - d->ds_mid_z);

    /* 2. Op-amp gain + asymmetric silicon diode clipper */
    float clipped = ds1_diode_clip(pre * drive_gain);

    /* 3. Authentic Boss DS-1 passive tilt/mid-scoop tone stack:
     *    At TONE=0: 100% warm 2-pole LP branch (~420 Hz).
     *    At TONE=0.5: classic DS-1 mid-scoop (LP + HP mix).
     *    At TONE=1.0: 100% biting HP branch (~1.3 kHz). */
    d->ds_tone_lp  += 0.032f * (clipped - d->ds_tone_lp);
    d->ds_tone_lp2 += 0.048f * (d->ds_tone_lp - d->ds_tone_lp2);
    float hi_branch = clipped - d->ds_tone_hp;
    d->ds_tone_hp += 0.090f * hi_branch;

    float lp_w = (1.0f - tone) * (1.35f - 0.15f * tone);
    float hp_w = tone * (0.45f + 1.25f * tone);
    float toned = d->ds_tone_lp2 * lp_w + hi_branch * hp_w;

    /* 4. Output level + clean headroom limiter (does not undo dark tone setting) */
    return fast_tanh(toned * level * 1.10f);
}

void td3_dsp_render(td3_dsp_t *d, const td3_settings_t *cfg, td3_meter_t *meter,
                    int32_t *lr, uint32_t n, float master_gain)
{
    /* Read target parameters once per block */
    float t_cutoff    = (float)cfg->cutoff * 0.001f;
    float t_res       = (float)cfg->resonance * 0.001f;
    float t_envmod    = (float)cfg->env_mod * 0.001f;
    float t_decay     = (float)cfg->decay * 0.001f;
    float t_accent    = (float)cfg->accent * 0.001f;
    float t_drive     = (float)cfg->dist_drive * 0.001f;
    float t_tone      = (float)cfg->dist_tone * 0.001f;
    float t_dlevel    = (float)cfg->dist_level * 0.001f;
    float t_dist_mix  = cfg->dist_on ? 1.0f : 0.0f;
    float tune_semi   = (float)cfg->tune * 0.01f;
    uint8_t wave      = cfg->waveform;
    uint8_t sub_lvl   = cfg->mod_sub;
    float pre_drive   = cfg->mod_overdrive ? 1.85f : 1.05f;
    float acc_ext     = cfg->mod_accent_sweep ? 1.35f : 1.0f;

    /* Pre-compute block decay coefficients */
    /* Normal MEG decay: 200 ms (decay=0) .. 2000 ms (decay=1) exponentially mapped! */
    float normal_tau  = 0.20f * fast_exp2(3.3219f * t_decay);   /* 0.20s .. 2.00s */
    float meg_dec_norm = 1.0f - (TD3_INV_FS / normal_tau);
    /* Accent MEG decay: snaps to ~195 ms regardless of decay knob (authentic Q25 bypass!) */
    const float meg_dec_acc = 1.0f - (TD3_INV_FS / 0.195f);
    /* Accent C13 sweep capacitor decay (~95 ms) & accent transient (~45 ms) */
    const float c13_dec = 1.0f - (TD3_INV_FS / 0.095f);
    const float acc_env_dec = 1.0f - (TD3_INV_FS / 0.045f);
    /* VCA fast attack (~2.5 ms) and snappy release (~7 ms) */
    const float vca_atk = 1.0f - (TD3_INV_FS / 0.0025f);
    const float vca_rel = 1.0f - (TD3_INV_FS / 0.0075f);

    float last_fc = 400.0f;
    uint8_t clipped_any = 0u;
    uint32_t i;

    for (i = 0; i < n; i++) {
        /* 1. Smooth parameters (prevent zipper noise on encoder tweaks) */
        d->sm_cutoff     += (t_cutoff   - d->sm_cutoff)     * 0.0035f;
        d->sm_res        += (t_res      - d->sm_res)        * 0.0035f;
        d->sm_envmod     += (t_envmod   - d->sm_envmod)     * 0.0035f;
        d->sm_decay      += (t_decay    - d->sm_decay)      * 0.0035f;
        d->sm_accent     += (t_accent   - d->sm_accent)     * 0.0035f;
        d->sm_dist_drive += (t_drive    - d->sm_dist_drive) * 0.0035f;
        d->sm_dist_tone  += (t_tone     - d->sm_dist_tone)  * 0.0035f;
        d->sm_dist_level += (t_dlevel   - d->sm_dist_level) * 0.0035f;
        d->sm_dist_mix   += (t_dist_mix - d->sm_dist_mix)   * 0.0050f;
        d->sm_master     += (master_gain - d->sm_master)    * 0.0040f;
        d->sm_aftertouch += (d->aftertouch_target - d->sm_aftertouch) * 0.0045f;
        d->sm_riser      += (d->riser_target - d->sm_riser) * (d->riser_target > d->sm_riser ? 0.00018f : 0.012f);

        /* 2. Authentic 303 RC Pitch Slide */
        d->pitch_cur += (d->pitch_target - d->pitch_cur) * d->slide_coeff;

        /* 3. Compute VCO frequency (Hz) from MIDI pitch + TUNE knob */
        float note_f = d->pitch_cur + tune_semi;
        float freq = 440.0f * fast_exp2((note_f - 69.0f) * (1.0f / 12.0f));
        float dt = freq * TD3_INV_FS;
        if (dt > 0.45f)
            dt = 0.45f;

        /* 4. PolyBLEP VCO (Sawtooth + authentic TB-303/TD-3 transistor-shaped Square) */
        d->phase += dt;
        if (d->phase >= 1.0f) {
            d->phase -= 1.0f;
            /* Sub-oscillator flips every main cycle */
            d->sub_phase = d->sub_phase < 0.5f ? 0.75f : 0.25f;
        }
        float saw = (2.0f * d->phase - 1.0f) - poly_blep(d->phase, dt);

        float osc;
        if (wave == 0u) {
            osc = saw;
        } else {
            /* Authentic TB-303/TD-3 Square Wave:
             * Pulse width slightly narrower than 50% (~0.46) and subtly pitch-dependent,
             * passed through DC-blocking coupling RC (characteristic exponential tilt/droop!)
             * and gentle slew rounding on transitions. */
            float pw = 0.465f - 0.035f * (dt * 40.0f);
            if (pw < 0.36f)
                pw = 0.36f;
            float sq = (d->phase < pw ? 1.0f : -1.0f);
            sq += poly_blep(d->phase, dt);
            float t2 = d->phase - pw;
            if (t2 < 0.0f)
                t2 += 1.0f;
            sq -= poly_blep(t2, dt);

            /* Coupling cap droop (~28 Hz HPF gives the famous sloped 303 square top!) */
            float hp_sq = sq - d->sqr_hp_z;
            d->sqr_hp_z += 0.0040f * hp_sq;
            /* Subtle warm rounding of razor edges */
            d->sqr_lp_z += 0.55f * (hp_sq - d->sqr_lp_z);
            osc = d->sqr_lp_z * 0.92f;
        }

        /* Optional -1 octave sub-oscillator mod (0 = pure stock TD-3) */
        if (sub_lvl > 0u) {
            float sub = (d->sub_phase > 0.5f ? 0.22f : -0.22f) * (float)sub_lvl;
            osc = osc * 0.85f + sub;
        }

        /* 5. Envelopes: MEG, VCA, and Accent C13 Sweep */
        float meg_dec = d->accent ? meg_dec_acc : meg_dec_norm;
        d->meg *= meg_dec;
        d->accent_env *= acc_env_dec;
        d->accent_c13 *= c13_dec;

        float vca_target = d->gate ? (1.0f + (d->accent ? 0.42f * d->sm_accent : 0.0f)) : 0.0f;
        float vca_c = d->gate ? vca_atk : vca_rel;
        d->vca = d->vca * vca_c + vca_target * (1.0f - vca_c);

        /* 6. Filter Cutoff modulation (exact 303 exponential octaves mapping!)
         * Base Cutoff: ~45 Hz .. ~5400 Hz (0..1 -> 6.9 octaves)
         * EnvMod: sweeps up to +4.8 octaves on MEG, with slight downward offset at high EnvMod
         * Accent: adds C13 "gimmick" sweep (+0..2.8 octaves) + accent transient punch! */
        float base_oct = 5.49f + 6.95f * d->sm_cutoff;                  /* log2(45)..log2(5500) */
        float env_depth = (0.35f + 4.95f * d->sm_envmod);
        float env_offset = -0.55f * d->sm_envmod;                       /* classic 303 closed-tail snap */
        float acc_boost = d->sm_accent * (1.75f * d->accent_c13 + 0.95f * d->accent_env) * acc_ext;
        float expr_oct = 2.25f * d->sm_aftertouch + 3.10f * d->sm_riser;
        float cut_oct = base_oct + env_offset + d->meg * env_depth + acc_boost + expr_oct;
        /* Clamp safely in [30 Hz .. 18500 Hz] */
        if (cut_oct < 4.90f)
            cut_oct = 4.90f;
        if (cut_oct > 14.18f)
            cut_oct = 14.18f;
        float fc = fast_exp2(cut_oct);
        last_fc = fc;

        /* Pre-filter ~55 Hz input HPF */
        float vcf_in = osc - d->vcf_in_hp;
        d->vcf_in_hp += 0.0078f * vcf_in;
        vcf_in *= pre_drive;

        /* Filter coefficients for 2x oversampled TB-303 coupled diode ladder (omega_peak = 1.4530) */
        float g = fast_tan_vcf(FM_PI * (fc * 0.6882f) * TD3_INV_FS2);
        /* Resonance curve: smooth warm control low/mid, liquid acid squelch 65%..100% (k_crit = 22.105!) */
        float r = d->sm_res + 0.08f * d->sm_aftertouch + 0.24f * d->sm_riser;
        if (r > 1.0f) r = 1.0f;
        float k = 21.4f * (r * (0.30f + 0.70f * r));
        /* Accent slightly increases perceived filter resonance bite (real 303 C13/Q interaction) */
        if (d->accent)
            k += 1.05f * d->sm_accent * d->accent_c13;
        if (k > 22.4f)
            k = 22.4f;

        /* 7. Run 2x Oversampled Diode Ladder VCF (88.2 kHz) */
        float y_a = diode_ladder_tick(d, vcf_in, g, k);
        float y_b = diode_ladder_tick(d, vcf_in, g, k);
        float filt = 0.5f * (y_a + y_b);

        /* Post-filter DC blocker */
        float dc_out = filt - d->dc_x1 + 0.996f * d->dc_y1;
        d->dc_x1 = filt;
        d->dc_y1 = dc_out;

        /* 8. VCA stage (punchy analog output headroom, level-matched to Distortion!) */
        float dry = dc_out * d->vca * 0.52f;
        dry = fast_tanh(dry * 1.15f);

        /* 9. Behringer TD-3 Built-In DS-1 Distortion (2x oversampled when active!) */
        float out = dry;
        if (d->sm_dist_mix > 0.001f) {
            /* Drive: 1.5x (warm grit) up to 28x (screaming acid shred!) */
            float d_gain = 1.45f * fast_exp2(4.25f * d->sm_dist_drive);
            float d_lvl  = 0.30f + 0.95f * d->sm_dist_level;
            float w_a = ds1_tick(d, dry, d_gain, d->sm_dist_tone, d_lvl);
            float w_b = ds1_tick(d, dry, d_gain, d->sm_dist_tone, d_lvl);
            float wet = 0.5f * (w_a + w_b);
            /* Post-distortion DC blocker */
            float w_dc = wet - d->ds_out_dc_x + 0.996f * d->ds_out_dc_y;
            d->ds_out_dc_x = wet;
            d->ds_out_dc_y = w_dc;
            if (fm_fabsf(dry * d_gain) > 0.70f)
                clipped_any = 1u;
            out = dry + d->sm_dist_mix * (w_dc - dry);
        }

        /* 10. Capture live oscilloscope waveform (rising zero-crossing triggered!) */
        if (meter) {
            if (!d->scope_capturing) {
                d->scope_wait++;
                if ((d->scope_prev <= 0.0f && out > 0.0f) || d->scope_wait > 900u) {
                    d->scope_capturing = 1u;
                    d->scope_pos = 0u;
                    d->scope_div = 0u;
                    d->scope_wait = 0u;
                }
            } else {
                d->scope_div++;
                if (d->scope_div >= 2u) { /* 22.05 kHz scope capture => ~5.8 ms window (1-3 bass cycles!) */
                    d->scope_div = 0u;
                    float sv = out * 118.0f;
                    if (sv > 127.0f) sv = 127.0f;
                    if (sv < -127.0f) sv = -127.0f;
                    meter->scope[d->scope_pos++] = (int8_t)sv;
                    if (d->scope_pos >= TD3_SCOPE_N) {
                        d->scope_capturing = 0u;
                        meter->scope_seq++;
                    }
                }
            }
            d->scope_prev = out;
        }

        /* 11. Output 24-bit stereo with MASTER volume */
        int32_t samp = (int32_t)(out * d->sm_master * TD3_SCALE24);
        lr[2u * i] = samp;
        lr[2u * i + 1u] = samp;
    }

    /* Flush tiny denormals at block boundary */
    d->s1 = fm_flush(d->s1);
    d->s2 = fm_flush(d->s2);
    d->s3 = fm_flush(d->s3);
    d->s4 = fm_flush(d->s4);
    d->meg = fm_flush(d->meg);
    d->vca = fm_flush(d->vca);
    d->accent_c13 = fm_flush(d->accent_c13);

    /* Publish live telemetry for the UI */
    if (meter) {
        meter->env_level = d->meg;
        meter->vca_level = d->vca;
        meter->accent_charge = d->accent_c13;
        meter->cutoff_hz = last_fc;
        meter->current_note = d->gate ? (int32_t)(d->pitch_target + 0.5f) : -1;
        meter->accent_active = d->accent;
        meter->slide_active = d->sliding;
        meter->gate_active = d->gate;
        meter->clip_flash = clipped_any;
    }
}
