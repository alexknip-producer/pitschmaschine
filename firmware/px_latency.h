/* SPDX-License-Identifier: GPL-3.0-only
 * Optional audio-side trace. Only CPU0 writes the trace and counters. CPU1
 * publishes a completion time before releasing its normal audio mailbox.
 * Readers copy the last published record, then format outside the interrupt.
 */
#pragma once
struct lat_record {
    uint32_t rx, source, rx_at, ready_at, tx_at, wait, mode;
};
static struct {
    struct lat_record work, trace[4];
    uint32_t writes, last_source, nb_id[2];
    uintptr_t rx_half, tx_half;
    uint32_t rx_again, tx_again, unfilled, overwritten;
    uint32_t skipped, repeated, late, bad_len, rx_gap;
    uint32_t irq_ticks, last_worker, sum[2], peak[2], avg[2], count;
    volatile uint32_t worker_ticks, ready_at;
} lat __attribute__((section(".bss.lo.latency"), aligned(4)));

static __attribute__((noinline)) void lat_rx(const void *half, int bytes)
{
    uint32_t at = fm1_ticks();
    uint32_t c1 = lat.worker_ticks;
    uint32_t usage[2] = {lat.irq_ticks, c1 - lat.last_worker};
    if (lat.work.rx) {
        uint32_t elapsed = at - lat.work.rx_at;
        if (elapsed > A_BUDGET + A_BUDGET / 2u)
            lat.rx_gap += (elapsed - A_BUDGET / 2u) / A_BUDGET;
        for (unsigned i = 0; i < 2; i++) {
            lat.sum[i] += usage[i];
            if (usage[i] > lat.peak[i]) lat.peak[i] = usage[i];
        }
        if (++lat.count == 256u) {
            for (unsigned i = 0; i < 2; i++) {
                lat.avg[i] = lat.sum[i] / 256u;
                lat.sum[i] = 0;
            }
            lat.count = 0;
        }
    }
    lat.irq_ticks = 0;
    lat.last_worker = c1;
    lat.rx_again += lat.rx_half == (uintptr_t)half;
    lat.rx_half = (uintptr_t)half;
    lat.bad_len += bytes != 8 * A_FR;
    lat.work.rx++;
    lat.work.rx_at = at;
    lat.work.wait = 0;
}

#ifndef LAT_ACTIVE_TX_HALF
static inline uintptr_t lat_active_tx_half(void)
{
    /* iis.bc: CON0 bit 12 selects the active DAT0 half, ADR0 is its base. */
    const uintptr_t base = *(volatile uint32_t *)0x12e10u;
    const unsigned active = (*(volatile uint16_t *)0x12e00u >> 12) & 1u;
    return base + active * (8u * A_FR);
}
#define LAT_ACTIVE_TX_HALF() lat_active_tx_half()
#endif

static __attribute__((noinline)) void lat_tx(const void *half, unsigned flags)
{
    lat.late += (uintptr_t)half == LAT_ACTIVE_TX_HALF();
    lat.work.tx_at = fm1_ticks();
    lat.work.ready_at = lat.ready_at;
    uint32_t id = lat.work.source;
    if (id && lat.last_source) {
        uint32_t delta = id - lat.last_source;
        if (!delta) lat.repeated++;
        else if (delta < 0x80000000u) lat.skipped += delta - 1u;
    }
    lat.last_source = id;
    struct lat_record *slot = &lat.trace[lat.writes % 4u];
    *slot = lat.work;
    slot->mode |= flags;
    __asm__ volatile("" ::: "memory");
    lat.writes++;
}
