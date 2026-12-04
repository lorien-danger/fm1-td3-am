/* SPDX-License-Identifier: MPL-2.0
 * Standalone DSP verification suite for TD-3-AM VCO, Diode Ladder VCF, Accent/Slide & DS-1 Distortion. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "td3_dsp.h"

static void default_cfg(td3_settings_t *c)
{
    memset(c, 0, sizeof *c);
    c->magic = TD3_MAGIC_PATCH;
    c->tune = 0;
    c->cutoff = 350;
    c->resonance = 720;
    c->env_mod = 700;
    c->decay = 400;
    c->accent = 750;
    c->dist_drive = 650;
    c->dist_tone = 550;
    c->dist_level = 650;
    c->dist_on = 0;
    c->waveform = 0;
}

static void write_wav(const char *path, const int32_t *lr, uint32_t frames)
{
    FILE *f = fopen(path, "wb");
    uint32_t data_bytes = frames * 4u;
    uint32_t riff_size = 36u + data_bytes;
    uint16_t fmt = 1, ch = 2, align = 4, bits = 16;
    uint32_t sr = 44100u, br = sr * 4u, sub1 = 16u;
    uint32_t i;
    if (!f) return;
    fwrite("RIFF", 1, 4, f); fwrite(&riff_size, 4, 1, f);
    fwrite("WAVEfmt ", 1, 8, f); fwrite(&sub1, 4, 1, f);
    fwrite(&fmt, 2, 1, f); fwrite(&ch, 2, 1, f);
    fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f);
    fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&data_bytes, 4, 1, f);
    for (i = 0; i < frames * 2u; i++) {
        int32_t v = lr[i] >> 8;
        if (v > 32767) v = 32767;
        if (v < -32768) v = -32768;
        int16_t s = (int16_t)v;
        fwrite(&s, 2, 1, f);
    }
    fclose(f);
}

int main(int argc, char **argv)
{
    td3_dsp_t d;
    td3_settings_t cfg;
    td3_meter_t m;
    int32_t buf[256 * 2];
    int fails = 0;
    const char *wav_out = (argc > 1 && argv[1][0]) ? argv[1] : NULL;

    /* 1. Stability sweep across extreme parameter corners */
    for (int wave = 0; wave <= 1; wave++) {
        for (int dist = 0; dist <= 1; dist++) {
            for (int cut = 0; cut <= 1000; cut += 500) {
                for (int res = 0; res <= 1000; res += 500) {
                    td3_dsp_init(&d);
                    default_cfg(&cfg);
                    cfg.waveform = (uint8_t)wave;
                    cfg.dist_on = (uint8_t)dist;
                    cfg.cutoff = (uint16_t)cut;
                    cfg.resonance = (uint16_t)res;
                    cfg.dist_drive = 1000;
                    cfg.accent = 1000;
                    cfg.env_mod = 1000;
                    td3_dsp_note_on(&d, 36, 1, 0);
                    int32_t peak = 0;
                    for (int b = 0; b < 40; b++) {
                        td3_dsp_render(&d, &cfg, &m, buf, 256, 0.8f);
                        for (int i = 0; i < 512; i++) {
                            int32_t a = buf[i] < 0 ? -buf[i] : buf[i];
                            if (a > peak) peak = a;
                        }
                        if (!isfinite(d.s1) || !isfinite(d.s4) || !isfinite(d.meg)) {
                            printf("FAIL: NaN/Inf at wave=%d dist=%d cut=%d res=%d\n", wave, dist, cut, res);
                            fails++;
                            break;
                        }
                    }
                    if (peak < 50000) {
                        printf("FAIL: silent output (peak=%d) at wave=%d dist=%d cut=%d res=%d\n",
                               peak, wave, dist, cut, res);
                        fails++;
                    }
                }
            }
        }
    }
    printf("[1] Extreme stability & signal level sweep: %s\n", fails == 0 ? "PASS" : "FAIL");

    /* 2. Slide circuit test: verify pitch smoothly glides without resetting MEG */
    td3_dsp_init(&d);
    default_cfg(&cfg);
    td3_dsp_note_on(&d, 36, 0, 0);
    for (int b = 0; b < 15; b++)
        td3_dsp_render(&d, &cfg, &m, buf, 256, 0.8f);
    float meg_before = d.meg;
    td3_dsp_note_on(&d, 48, 0, 1); /* Slide up 1 octave */
    td3_dsp_render(&d, &cfg, &m, buf, 256, 0.8f);
    float pitch_early = d.pitch_cur;
    float meg_after = d.meg;
    for (int b = 0; b < 35; b++)
        td3_dsp_render(&d, &cfg, &m, buf, 256, 0.8f);
    float pitch_late = d.pitch_cur;
    if (!(pitch_early > 36.2f && pitch_early < 41.0f && pitch_late > 46.5f && meg_after <= meg_before)) {
        printf("FAIL: slide test early=%.2f late=%.2f meg=%.3f->%.3f\n",
               pitch_early, pitch_late, meg_before, meg_after);
        fails++;
    } else {
        printf("[2] Slide RC glide test: early=%.2f -> late=%.2f (target 48.0), MEG continuous (%.3f->%.3f): PASS\n",
               pitch_early, pitch_late, meg_before, meg_after);
    }

    /* 3. Accent C13 buildup & decay shortening test */
    td3_dsp_init(&d);
    default_cfg(&cfg);
    cfg.decay = 1000; /* Long 2s decay on normal note */
    cfg.accent = 900;
    td3_dsp_note_on(&d, 36, 0, 0);
    for (int b = 0; b < 30; b++)
        td3_dsp_render(&d, &cfg, &m, buf, 256, 0.8f);
    float meg_norm_tail = d.meg;

    td3_dsp_init(&d);
    td3_dsp_note_on(&d, 36, 1, 0);
    float c13_first = d.accent_c13;
    for (int b = 0; b < 30; b++)
        td3_dsp_render(&d, &cfg, &m, buf, 256, 0.8f);
    float meg_acc_tail = d.meg;
    /* Second consecutive accent shortly after first should build C13 higher */
    td3_dsp_note_on(&d, 36, 1, 0);
    float c13_build = d.accent_c13;
    if (!(meg_acc_tail < meg_norm_tail * 0.6f && c13_build > c13_first)) {
        printf("FAIL: accent test norm_tail=%.3f acc_tail=%.3f c13=%.3f->%.3f\n",
               meg_norm_tail, meg_acc_tail, c13_first, c13_build);
        fails++;
    } else {
        printf("[3] Accent Q25 decay snap (%.3f vs %.3f) + C13 buildup (%.3f -> %.3f): PASS\n",
               meg_acc_tail, meg_norm_tail, c13_first, c13_build);
    }

    /* 4. DS-1 Distortion Tone tilt test: high-frequency energy increases when Tone goes 0 -> 1000 */
    double hf_dark = 0.0, hf_bright = 0.0;
    for (int pass = 0; pass < 2; pass++) {
        td3_dsp_init(&d);
        default_cfg(&cfg);
        cfg.dist_on = 1;
        cfg.dist_drive = 850;
        cfg.dist_tone = pass == 0 ? 50 : 950;
        cfg.dist_level = 700;
        /* Let smoothers settle to knob positions before triggering the note */
        for (int w = 0; w < 20; w++)
            td3_dsp_render(&d, &cfg, &m, buf, 256, 0.8f);
        td3_dsp_note_on(&d, 36, 1, 0);
        double diff_sum = 0.0, pow_sum = 0.0;
        int32_t prev = 0;
        for (int b = 0; b < 30; b++) {
            td3_dsp_render(&d, &cfg, &m, buf, 256, 0.8f);
            for (int i = 0; i < 256; i++) {
                int32_t s = buf[2 * i];
                double df = (double)(s - prev);
                diff_sum += df * df;
                pow_sum += (double)s * (double)s;
                prev = s;
            }
        }
        double brightness = sqrt(diff_sum / (pow_sum + 1.0));
        if (pass == 0) hf_dark = brightness;
        else hf_bright = brightness;
    }
    if (!(hf_bright > hf_dark * 2.0)) {
        printf("FAIL: DS-1 tone tilt test dark=%.4f bright=%.4f\n", hf_dark, hf_bright);
        fails++;
    } else {
        printf("[4] DS-1 Distortion tone tilt (normalized HF brightness ratio = %.2fx): PASS\n", hf_bright / hf_dark);
    }

    /* 5. Render an acid pattern demo WAV (clean -> squelch -> DS-1 distortion!) */
    const int notes[16] = {36, 36, 48, 36, 39, 36, 43, 36, 36, 46, 48, 36, 43, 41, 39, 34};
    const int acc[16]   = { 1,  0,  1,  0,  0,  0,  1,  0,  1,  0,  1,  0,  0,  1,  0,  1};
    const int sld[16]   = { 0,  0,  1,  0,  1,  0,  0,  0,  0,  1,  1,  0,  0,  1,  1,  0};
    uint32_t step_samps = (uint32_t)(44100.0 / (135.0 / 60.0 * 4.0)); /* 135 BPM 16ths */
    uint32_t total_steps = 64;
    uint32_t total_frames = total_steps * step_samps;
    int32_t *wav = (int32_t *)calloc(total_frames * 2u, sizeof(int32_t));
    td3_dsp_init(&d);
    default_cfg(&cfg);
    uint8_t prev_slide = 0;
    for (uint32_t st = 0; st < total_steps; st++) {
        uint32_t idx = st % 16u;
        /* Sweep cutoff up, toggle distortion ON on bar 3, switch to square on bar 4! */
        cfg.cutoff = (uint16_t)(180 + (st * 11) % 680);
        cfg.resonance = 820;
        cfg.dist_on = st >= 32 ? 1u : 0u;
        cfg.waveform = st >= 48 ? 1u : 0u;
        td3_dsp_note_on(&d, notes[idx], (uint8_t)acc[idx], prev_slide);
        uint32_t gate_len = sld[idx] ? step_samps : (step_samps * 55u / 100u);
        uint32_t pos = st * step_samps;
        uint32_t rem = step_samps;
        uint32_t done = 0;
        while (rem > 0) {
            uint32_t chunk = rem > 256u ? 256u : rem;
            if (done < gate_len && done + chunk >= gate_len && !sld[idx]) {
                uint32_t pre = gate_len - done;
                if (pre) td3_dsp_render(&d, &cfg, &m, wav + (pos + done) * 2u, pre, 0.85f);
                td3_dsp_note_off(&d);
                if (chunk > pre) td3_dsp_render(&d, &cfg, &m, wav + (pos + done + pre) * 2u, chunk - pre, 0.85f);
            } else {
                td3_dsp_render(&d, &cfg, &m, wav + (pos + done) * 2u, chunk, 0.85f);
            }
            done += chunk;
            rem -= chunk;
        }
        prev_slide = (uint8_t)sld[idx];
    }
    if (wav_out)
        write_wav(wav_out, wav, total_frames);
    free(wav);
    printf("[5] Rendered 4-bar acid demo (%u frames)\n", total_frames);

    return fails ? 1 : 0;
}
