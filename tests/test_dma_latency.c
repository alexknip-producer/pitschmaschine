/* SPDX-License-Identifier: GPL-3.0-only
 * Model LRCK, alternating SDK half addresses, and the real callback-order code.
 * Consume every stereo frame before the boundary IRQ. A whole half remains in
 * flight after the IRQ. The engine tests independently check the NAM stage. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "px_dsp.h"

#define FR OP_AUDIO_FRAMES
#define PERIOD (FR * 1000000u / 44100u * 24u)
#define A_ORDER_TICKS (PERIOD / 2u)
#define A_FR FR
#define A_BUDGET PERIOD
#define OP_LATENCY_DIAG 1
static uint32_t ticks;
static uint32_t fm1_ticks(void) { return ticks; }
static int32_t rx[2][2 * FR], tx[2][2 * FR], previous[2 * FR], result[2 * FR];
static int pipelined;
static uintptr_t active;
#define LAT_ACTIVE_TX_HALF() active
#include "px_latency.h"
static void a_block(const uint8_t *data, int len)
{
    assert(len == sizeof result);
    lat_rx(data, len);
    lat.work.source = pipelined ? lat.work.rx - 1u : lat.work.rx;
    lat.ready_at = fm1_ticks();
    memcpy(result, pipelined ? (const void *)previous : (const void *)data, len);
    memcpy(previous, data, len);
}
static void a_send(int32_t *out, uint32_t n)
{
    assert(n == FR);
    memcpy(out, result, sizeof result);
    lat_tx(out, 0);
}
#include "px_aorder.h"

int main(void)
{
    /* The counters must average occupied timer ticks, including worker
     * counter wrap, and keep peaks across the end of the first window. */
    lat.worker_ticks = UINT32_MAX - 50u;
    lat_rx(rx[0], sizeof rx[0]);
    for (unsigned i = 0; i < 256; i++) {
        lat.irq_ticks = 100 + 2 * (i % 2);
        lat.worker_ticks += 40 + 4 * (i % 2);
        ticks += PERIOD;
        lat_rx(rx[(i + 1u) % 2u], sizeof rx[0]);
    }
    assert(lat.avg[0] == 101 && lat.peak[0] == 102);
    assert(lat.avg[1] == 42 && lat.peak[1] == 44);
    for (pipelined = 0; pipelined <= 1; pipelined++) {
        const int lag = (2 + pipelined) * FR;
        memset(tx, 0, sizeof tx);
        memset(previous, 0, sizeof previous);
        memset(&lat, 0, sizeof lat);
        ticks = UINT32_MAX - 200;
        uint32_t seed = 993;
        for (int b = 0; b < 100000; b++) {
            int h = b & 1;
            for (int i = 0; i < FR; i++) {
                int sample = 1 + b * FR + i;
                int expected = sample > lag ? sample - lag : 0;
                assert(tx[h][2*i] == expected && tx[h][2*i+1] == -expected);
                rx[h][2*i] = sample;
                rx[h][2*i+1] = -sample;
            }
            active = (uintptr_t)tx[h ^ 1];
            ticks += PERIOD;
            seed = 1664525u * seed + 1013904223u;
            if (seed >> 31) a_dec(0, (uint8_t *)tx[h], sizeof tx[h], 0);
            ticks += 100;
            a_enc(0, (uint8_t *)rx[h], sizeof rx[h], 1);
            if (!(seed >> 31)) a_dec(0, (uint8_t *)tx[h], sizeof tx[h], 0);
        }
        assert(lat.writes == 100000 && !lat.unfilled && !lat.overwritten && !lat.skipped);
        assert(!lat.repeated && !lat.rx_again && !lat.tx_again && !lat.late && !lat.bad_len);
        struct lat_record r = lat.trace[(lat.writes - 1u) % 4u];
        assert(r.rx - r.source == pipelined && !lat.rx_gap);

        /* Lose RX, then deliver two RXs while TX is missing. Also inject a
         * wrong length on TX and a writer finishing inside the active half. */
        a_dec(0, (uint8_t *)tx[0], sizeof tx[0], 0);
        ticks += 3 * PERIOD;
        a_enc(0, (uint8_t *)rx[0], sizeof rx[0], 1);
        a_enc(0, (uint8_t *)rx[0], sizeof rx[0], 1);
        active = (uintptr_t)tx[0];
        a_dec(0, (uint8_t *)tx[0], sizeof tx[0], 0);
        a_dec(0, (uint8_t *)tx[1], sizeof tx[1] - 8, 0);
        a_dec(0, (uint8_t *)tx[0], sizeof tx[0], 0);
        assert(lat.unfilled == 2 && lat.overwritten == 1 && lat.rx_again == 1);
        assert(lat.tx_again == 1 && lat.late == 2 && lat.bad_len == 1);
        assert(lat.skipped == 1 && lat.repeated == 1 && lat.rx_gap == 2);
        printf("DMA model FR=%d pipeline=%d lag=%d frames, 100000 halves in order\n", FR, pipelined, lag);
    }
}
