/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

/* Main loop is the sole producer of USB channel packets. The ADC ISR owns the
 * detector on CPU0; CPU1 never touches it. Aligned words carry configuration
 * and the latest desired voice, so a full USB ring cannot discard a release. */
static volatile uint32_t note_config, note_generation, note_desired, note_ack;
static uint8_t note_hold;
static uint32_t note_sent, note_channel, note_cut, note_used, note_recover;

static void note_packet(int status, unsigned channel, unsigned a, unsigned b)
{
    midi_out_try((status >> 4) | ((status + channel) << 8) | (a << 16) | (b << 24));
}

static void note_service(int ready, unsigned usb_generation)
{
    static uint32_t previous_config, previous_preset, previous_usb;
    static int was_ready, was_held;
    const uint8_t *q = PRESET.p[PX_B_SYN];
    int enabled = PRESET.on[PX_B_SYN] && PRESET.type[PX_B_SYN] == PX_SYN_MIDI;
    unsigned channel = PRESET.p[PX_B_COMP][PX_OCT0_SLOT] * 16u / 101u;
    unsigned config = !enabled ? 0 : (1u << 22) | q[0] | ((q[1]*49u/101u) << 7)
        | ((q[2]>=50) << 14) | ((q[3]>=50) << 15) | ((q[4]*4u/101u) << 16) | (channel << 18);
    if (config != previous_config || previous_preset != midi_preset_generation) {
        if ((previous_config >> 18) != (config >> 18) || previous_preset != midi_preset_generation)
            note_cut = 1;
        previous_config = config;
        previous_preset = midi_preset_generation;
        note_config = config;
        note_generation++;
    }
    if ((!ready && was_ready) || previous_usb != usb_generation) {
        note_recover |= note_used;
        note_sent = 0;
    }
    previous_usb = usb_generation;
    was_ready = ready;
    if (!ready) return;
    for (unsigned ch = 0; note_recover && ch < 16; ch++) {
        if (!(note_recover & (1u << ch))) continue;
        if (midi_out_room() < 2) return;
        note_packet(0xb0, ch, 123, 0);
        note_packet(0xe0, ch, 0, 64);
        note_recover &= ~(1u << ch);
    }
    uint32_t want = config && note_ack == note_generation ? note_desired : 0;
    int hold = enabled && note_hold;
    int force = note_cut || (note_sent && channel != note_channel);
    if (hold && !force) { was_held = 1; return; }
    int restart = force || ((note_sent ^ want) & 255u) || (!was_held && (note_sent >> 29) != (want >> 29));
    /* Reserve the entire Off / centre / new bend / On transition. Remember
     * an observed release even if another attack arrives before USB drains. */
    if (midi_out_room() < 4) {
        if (note_sent && restart) note_cut = 1;
        return;
    }
    if (note_sent && restart) {
        note_packet(0x80, note_channel, (note_sent & 255u)-1, 0);
        if (((note_sent >> 8) & 16383u) != 8192) note_packet(0xe0, note_channel, 0, 64);
        note_sent = 0;
    }
    was_held = hold;
    note_cut = 0;
    if (hold || !want) return;
    int bend = (want >> 8) & 16383, previous = note_sent ? (note_sent >> 8) & 16383 : 8192;
    if (bend - previous > 12 || previous - bend > 12 || (!note_sent && bend != previous) || (bend == 8192 && bend != previous))
        note_packet(0xe0, channel, bend & 127, bend >> 7);
    else want = (want & ~(16383u << 8)) | ((uint32_t)previous << 8);
    if (!note_sent) note_packet(0x90, channel, (want & 255u)-1, (want >> 22) & 127);
    note_channel = channel;
    note_used |= 1u << channel;
    note_sent = want;
}
