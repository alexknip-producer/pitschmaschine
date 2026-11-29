/* SPDX-License-Identifier: GPL-3.0-only
 * Compare actual stereo sample bytes for the same performance, controls and
 * wet returns, at two DMA cadences. Engine slices remain 64 in both builds.
 * The separate lp_test checks pipeline stream alignment and both NAM workers. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "px_dsp.h"
#include "px_nam.h"
#include "px_nam_factory.h"
#ifndef OP_AUDIO_FRAMES
#define OP_AUDIO_FRAMES 128 /* allow running the fixture against release 54.3 */
#endif

static px_engine engine;
static float left[64], right[64], input[64];

static unsigned model_reads, ir_reads;

/* Exercise the same callbacks used by flash-backed user slots with known,
 * full-size weights and impulse responses. The counters detect fallback. */
int px_nam_user(int slot, char *name, float *level, float *weights)
{
    if (slot < 0 || slot > 1) return 0;
    strcpy(name, slot ? "USER B" : "USER A");
    *level = PXN_FLVL[slot];
    if (weights) {
        memcpy(weights, PXN_FW[slot], sizeof PXN_FW[slot]);
        model_reads++;
    }
    return 1;
}
int px_ir_user(int slot, char *name, float *taps)
{
    if (slot < 0 || slot > 1) return 0;
    strcpy(name, slot ? "ROOM B" : "ROOM A");
    if (taps) {
        taps[0] = 0.7f;
        for (int i = 1; i < PX_IR_LEN; i++)
            taps[i] = 0.02f * sinf((slot + 1) * 0.13f * i) * expf(-i / 180.0f);
        ir_reads++;
    }
    return 1;
}

int main(int argc, char **argv)
{
    const int rapid = argc == 3 && !strcmp(argv[2], "rapid");
    const int soak = argc == 3 && !strcmp(argv[2], "soak");
    if (!rapid && !soak && argc != 2) return 1;
    FILE *out = fopen(argv[1], "wb");
    if (!out) return 1;
    px_engine_init(&engine, 44100.0f);
    px_wet_mode(&engine, 1, 256);
    px_engine_tails(&engine, 1);
    unsigned seed = 1;
    const int scenes = soak ? 1 : rapid ? 128 : 12;
    const int duration = soak ? (120 * 44100 / 128 + 1) * 128 : rapid ? 512 : 65536;
    for (int scene = 0; scene < scenes; scene++) {
        px_preset_t p;
        px_preset_factory(&p, scene % 12);
        for (int i = 0; i < PX_NBLK; i++) p.on[i] = 1;
        p.type[PX_B_DRIVE] = scene % PX_DRV_COUNT;
        p.type[PX_B_MOD] = scene % PX_MOD_COUNT;
        p.type[PX_B_PITCH] = scene % PX_PIT_COUNT;
        p.type[PX_B_DELAY] = scene % PX_DLY_COUNT;
        p.type[PX_B_REVERB] = scene % PX_REV_COUNT;
        p.type[PX_B_SYN] = scene % PX_SYN_COUNT;
        p.p[PX_B_AMP][0] = px_nam_knob(scene);
        if (rapid || soak) {
            p.type[PX_B_AMP] = PX_AMP_NAM;
            p.p[PX_B_AMP][0] = px_nam_knob(PX_NAM_NFACT + scene % 2);
            p.type[PX_B_CAB] = PX_CAB_IR;
            p.p[PX_B_CAB][0] = px_ir_knob(scene % 2);
        }
        px_engine_set(&engine, &p);
        for (int at = 0; at < duration; at += 64) {
            if (!soak && at == 32768) {
                p.on[PX_B_DELAY] = p.on[PX_B_REVERB] = 0;
                px_engine_prepare(&engine, &p);
                px_engine_knobs(&engine, &p);
            }
            if (at % OP_AUDIO_FRAMES == 0) px_wet_swap(&engine);
            for (int i = 0; i < 64; i++) {
                seed = 1664525u * seed + 1013904223u;
                input[i] = soak || at < 49152 ? 0.2f * sinf(0.015f * (at + i)) + (seed >> 16) * 0.0000005f : 0;
            }
            px_engine_out(&engine, soak || scene % 2 ? PX_OUT_STEREO : PX_OUT_BASS, right);
            px_engine_process(&engine, input, left, 64);
            if ((at + 64) % OP_AUDIO_FRAMES == 0 && !px_wet_run(&engine, 0, 0)) return 1;
            for (int i = 0; i < 64; i++)
                if (!isfinite(left[i]) || !isfinite(right[i])) return 1;
            if (fwrite(left, sizeof *left, 64, out) != 64 || fwrite(right, sizeof *right, 64, out) != 64) return 1;
        }
    }
    if ((rapid || soak) && (model_reads < (unsigned)scenes || ir_reads < (unsigned)scenes)) return 1;
    return fclose(out) != 0;
}
