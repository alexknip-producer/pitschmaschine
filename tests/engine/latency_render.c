/* SPDX-License-Identifier: GPL-3.0-only
 * Compare actual stereo sample bytes for the same performance, controls and
 * wet returns, at two DMA cadences. Engine slices remain 64 in both builds.
 * The separate lp_test checks pipeline stream alignment and both NAM workers. */
#include <math.h>
#include <stdio.h>
#include "px_dsp.h"
#ifndef OP_AUDIO_FRAMES
#define OP_AUDIO_FRAMES 128 /* allow running the fixture against release 54.3 */
#endif

static px_engine engine;
static float left[64], right[64], input[64];

int main(int argc, char **argv)
{
    if (argc != 2) return 1;
    FILE *out = fopen(argv[1], "wb");
    if (!out) return 1;
    px_engine_init(&engine, 44100.0f);
    px_wet_mode(&engine, 1, 256);
    px_engine_tails(&engine, 1);
    unsigned seed = 1;
    for (int scene = 0; scene < 12; scene++) {
        px_preset_t p;
        px_preset_factory(&p, scene);
        for (int i = 0; i < PX_NBLK; i++) p.on[i] = 1;
        p.type[PX_B_DRIVE] = scene % PX_DRV_COUNT;
        p.type[PX_B_MOD] = scene % PX_MOD_COUNT;
        p.type[PX_B_PITCH] = scene % PX_PIT_COUNT;
        p.type[PX_B_DELAY] = scene % PX_DLY_COUNT;
        p.type[PX_B_REVERB] = scene % PX_REV_COUNT;
        p.type[PX_B_SYN] = scene % PX_SYN_COUNT;
        p.p[PX_B_AMP][0] = px_nam_knob(scene);
        px_engine_set(&engine, &p);
        for (int at = 0; at < 65536; at += 64) {
            if (at == 32768) {
                p.on[PX_B_DELAY] = p.on[PX_B_REVERB] = 0;
                px_engine_prepare(&engine, &p);
                px_engine_knobs(&engine, &p);
            }
            if (at % OP_AUDIO_FRAMES == 0) px_wet_swap(&engine);
            for (int i = 0; i < 64; i++) {
                seed = 1664525u * seed + 1013904223u;
                input[i] = at < 49152 ? 0.2f * sinf(0.015f * (at + i)) + (seed >> 16) * 0.0000005f : 0;
            }
            px_engine_out(&engine, scene % 2 ? PX_OUT_STEREO : PX_OUT_BASS, right);
            px_engine_process(&engine, input, left, 64);
            if ((at + 64) % OP_AUDIO_FRAMES == 0 && !px_wet_run(&engine, 0, 0)) return 1;
            for (int i = 0; i < 64; i++)
                if (!isfinite(left[i]) || !isfinite(right[i])) return 1;
            if (fwrite(left, sizeof *left, 64, out) != 64 || fwrite(right, sizeof *right, 64, out) != 64) return 1;
        }
    }
    return fclose(out) != 0;
}
