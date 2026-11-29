/* SPDX-License-Identifier: GPL-3.0-only
 * Exercise the layer handoff with two independently scheduled host threads.
 * Drain and join before each model switch, as audio_apply does on the pedal.
 * lp_test separately exercises a stalled worker and the 64-frame POST join. */
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#define PXN_HOST_THREADS 1
#include "px_dsp.c"

enum { GROUPS = 1024, FRAMES = GROUPS * PXN_N };
static float signal[FRAMES], expected[FRAMES], actual[FRAMES];
static pxn_lpm mailbox;

static void *worker(void *arg)
{
    pxn_model *model = arg;
    for (unsigned done = 0; done < GROUPS;) {
        if (pxn_lp_b(model)) done++;
        else sched_yield();
        if (!(done % 97u)) sched_yield();
    }
    return NULL;
}

int main(void)
{
    unsigned seed = 765;
    pxn_set_lp(&mailbox, sizeof mailbox);
    for (unsigned i = 0; i < FRAMES; i++) {
        seed = seed * 1664525u + 1013904223u;
        signal[i] = (int)((seed >> 16) - 32768u) / 65536.0f;
    }
    alarm(120);
    for (int id = 0; id < PX_NAM_NFACT; id++) {
        float level;
        if (nam_load(id, &level)) return 1;
        pxn_mode_v = 0;
        pxn_reset(&px_nam_m);
        for (unsigned i = 0; i < FRAMES; i += PXN_N)
            pxn_process(&px_nam_m, signal + i, expected + i, PXN_N);
        pxn_mode_v = 5;
        pxn_reset(&px_nam_m);
        pxn_lp_reset();
        pthread_t thread;
        if (pthread_create(&thread, NULL, worker, &px_nam_m)) return 1;
        for (unsigned i = 0; i < FRAMES; i += PXN_N) {
            seed = seed * 1664525u + 1013904223u;
            pxn_lp_split((int)((seed >> 16) % PXN_NL));
            if (seed & 64u) pxn_lp_force();
            pxn_lp_a(&px_nam_m, signal + i, actual + i);
            if (seed & 256u) sched_yield();
        }
        if (pthread_join(thread, NULL) || pxn_lp_queued() || pxn_lp_gave_up() ||
            memcmp(actual, expected, sizeof expected)) {
            fprintf(stderr, "Concurrent layer split differs on model %d\n", id);
            return 1;
        }
    }
    printf("Concurrent NAM: %d models, %d handoffs each, bit-identical\n", PX_NAM_NFACT, GROUPS);
    return 0;
}
