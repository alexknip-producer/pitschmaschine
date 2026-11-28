/* SPDX-License-Identifier: GPL-3.0-only */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "px_dsp.h"

enum { RATE = 44100, FRAMES = 16384 };
static px_engine engine;
static float out[FRAMES];
static int failures;

static void check(int ok, const char *name)
{
    if (!ok) { printf("FAIL: %s\n", name); failures++; }
}

static double hz(double note) { return 440.0 * pow(2.0, (note - 69) / 12.0); }

static double amplitude(double frequency)
{
    const double step = frequency * 6.283185307179586 / RATE;
    double re = 0, im = 0;
    for (int i = FRAMES / 2; i < FRAMES; i++) {
        double sample = out[i] * (0.5 - 0.5 * cos(i * 12.566370614359172 / FRAMES));
        re += sample * cos(i * step);
        im += sample * sin(i * step);
    }
    return 8.0 * hypot(re, im) / FRAMES;
}

static void render(px_preset_t p, int note, int reset)
{
    const double step = hz(note) * 6.283185307179586 / RATE;
    if (reset) {
        px_engine_init(&engine, RATE);
        px_engine_set(&engine, &p);
    } else px_engine_knobs(&engine, &p);
    for (int i = 0; i < FRAMES; i += PX_MAX_BLOCK) {
        float in[PX_MAX_BLOCK];
        for (int k = 0; k < PX_MAX_BLOCK; k++) {
            const double phase = (i + k) * step;
            in[k] = (float)(0.13 * sin(phase) + 0.05 * sin(2 * phase) + 0.025 * sin(3 * phase));
        }
        px_engine_process(&engine, in, out + i, PX_MAX_BLOCK);
    }
}

static void bass_phrase(px_preset_t *p, int start, int finish, int soft, int vibrato)
{
    px_engine_init(&engine, RATE);
    px_engine_set(&engine, p);
    double phase = 0;
    int first = -1, wrong = 0, changes = 0, last = 0;
    for (int i = 0; i < RATE / 2; i += PX_MAX_BLOCK) {
        float in[PX_MAX_BLOCK];
        for (int k = 0; k < PX_MAX_BLOCK; k++) {
            double t = (i + k) / (double)RATE;
            double slide = fmin(1, fmax(0, (t - 0.16) / 0.16));
            double note = start + slide * (finish - start) + (vibrato ? 0.48 * sin(38 * t) : 0);
            phase += 6.283185307 * 440 * pow(2, (note - 69) / 12) / RATE;
            double env = fmin(1, t / (soft ? 0.035 : 0.002));
            in[k] = env * (0.042 * sin(phase) + 0.15 * sin(2 * phase) + 0.016 * sin(3 * phase));
        }
        px_engine_process(&engine, in, out, PX_MAX_BLOCK);
        int note = engine.harm.note;
        if (note && first < 0) first = i + PX_MAX_BLOCK;
        if (note && (note < start || note > finish)) wrong++;
        if (last && note != last) changes++;
        last = note;
    }
    printf("bass %d -> %d, first lock %.1f ms, outside-range blocks %d, changes %d\n",
           start, finish, 1000.0 * first / RATE, wrong, changes);
    check(first > 0 && first < RATE / 8 && !wrong && last == finish && changes == finish - start,
          "bass captures and follows the fretless phrase");
}

#if PX_OWN_FX
static void midi_slide(int index, int span)
{
    px_mid_detector d = {0};
    uint32_t config = 40 | (48u<<7) | ((unsigned)index<<16);
    int previous = -1, rebases = 0, worst = 0;
    double phase = 0;
    for (int i=0; i<RATE*2; i+=128) {
        uint32_t adc[256] = {0};
        for (int j=0; j<128; j++) {
            double t = (i+j)/(double)RATE;
            double pitch = 46 + (span+1.2)*fmin(1,fmax(0,t-.2));
            phase += 6.283185307*hz(pitch)/RATE;
            adc[2*j]=(uint32_t)(int32_t)(.1*sin(phase)*8388608);
        }
        uint32_t state = px_mid_detect(&d,adc,128,config,1);
        if (!state) continue;
        int anchor=(int)(state&255)-1;
        if (previous>=0 && anchor!=previous) {
            rebases++;
            int jump=anchor-previous;
            if (jump>worst) worst=jump;
        }
        previous=anchor;
        check(((state>>22)&127)==100,"fixed velocity");
    }
    check(rebases==1 && worst==span && previous==70+span,"continuous slide rebases once outside bend range, with +24 transpose");
}

static void midi_audio(void)
{
    static float reference[FRAMES];
    px_preset_t p; px_preset_factory(&p,1);
    px_preset_set_type(&p,PX_B_SYN,PX_SYN_MIDI);
    p.on[PX_B_SYN]=0; render(p,45,1);
    memcpy(reference,out,sizeof out);
    p.on[PX_B_SYN]=1; render(p,45,1);
    check(!memcmp(reference,out,sizeof out),"MIDI OUT preserves every rendered output sample in an existing preset");
}

static void midi_phrase(int note, int bass, int range)
{
    px_mid_detector d = {0};
    uint32_t cfg = 40 | (24u<<7) | (1u<<14) | (bass<<15) | (range<<16);
    int quiet_velocity = 0, loud_velocity = 0;
    int first = 0, serial = 0, repeated = 0, highbend = 0, wrong = 0;
    double phase = 0;
    uint32_t state = 0;
    for (int i=0; i<RATE; i+=128) {
        uint32_t adc[256] = {0};
        for (int j=0; j<128; j++) {
            double t = (i+j)/(double)RATE;
            double slide = t > 0.18 && t < 0.48 ? 1.4*sin((t-0.18)*3.14159/.3) : 0;
            phase += 6.2831853*hz(note + (range ? slide + 0.1*sin(t*31) : 0))/RATE;
            double amp = t < .05 || t > .80 ? 0.0002 : t < .53 ? .012 : .09;
            adc[2*j]=(uint32_t)(int32_t)(amp*(sin(phase)+0.18*sin(2*phase))*8388608);
        }
        state=px_mid_detect(&d,adc,128,cfg,1);
        if (!state) continue;
        if (!first) { first=i+128; serial=state>>29; quiet_velocity=(state>>22)&127; }
        if ((int)(state>>29)!=serial) { repeated=i; loud_velocity=(state>>22)&127; }
        if (((int)(state&255)-1)!=note || i < RATE*.05 || (i<RATE*.53 && repeated)) wrong++;
        if (((state>>8)&16383)>8400) highbend=1;
    }
    printf("MIDI %d range %d: lock %.1f ms, wrong blocks %d\n",note,range,1000.0*first/RATE-50,wrong);
    check(first && !wrong && repeated && loud_velocity > quiet_velocity && !state && (!range || highbend), "quiet attack, steady anchor, repeated attack, gate closes");
}
#endif

int main(void)
{
#if PX_OWN_FX
    midi_audio(); midi_slide(1,2); midi_slide(2,12); midi_slide(3,24);
    for (int r=0; r<4; r++) { midi_phrase(23,1,r); midi_phrase(28,1,r); midi_phrase(64,0,r); }
#endif
    px_preset_t p;
    px_preset_factory(&p, 0);
    memset(p.on, 0, sizeof p.on);
    p.p[PX_B_GATE][PX_PATCH_LEVEL] = 50;
    p.on[PX_B_PITCH] = 1;
    px_preset_set_type(&p, PX_B_PITCH, PX_PIT_HARMONY);
    uint8_t *q = p.p[PX_B_PITCH];
    check(!q[2] && !q[3] && !q[4], "default fixed with a single voice");
    q[0] = (uint8_t)px_harm_value_v43(0, 65);                         /* +3rd (four semitones in fixed mode) */
    q[1] = 85;

    render(p, 52, 1);                   /* E3 */
    check(amplitude(hz(56)) > 0.05 && amplitude(hz(55)) < 0.015, "fixed major third on E");
    check(engine.harm.filled == 0, "fixed mode does not run the detector");

    q[2] = 16;                         /* C major */
    render(p, 52, 0);
    check(amplitude(hz(55)) > 0.05 && amplitude(hz(56)) < 0.015, "C major harmonises E to G");
    render(p, 48, 0);
    check(amplitude(hz(52)) > 0.05 && amplitude(hz(51)) < 0.015, "C major follows a note change and harmonises C to E");
    check(amplitude(hz(48)) > 0.10 && amplitude(hz(55)) < 0.015, "dry C with voice two off");

    q[2] = 28;                         /* C natural minor */
    q[4] = (uint8_t)px_harm_value_v43(1, 85);                         /* +5th */
    render(p, 48, 0);
    check(amplitude(hz(51)) > 0.03 && amplitude(hz(55)) > 0.03, "C minor adds Eb and G");
    q[4] = 0;
    render(p, 48, 0);
    check(amplitude(hz(51)) > 0.05 && amplitude(hz(55)) < 0.015, "voice two turns off while playing");

    q[3] = 20;                         /* D natural minor */
    render(p, 50, 0);
    check(amplitude(hz(53)) > 0.05, "key change to D minor");

    render(p, 40, 0);                   /* low E on a standard guitar */
    check(engine.harm.note == 40, "low guitar E locks");
    render(p, 88, 0);                   /* E at the 24th fret on the high string */
    check(engine.harm.note == 88, "high guitar E locks");
    float silence[PX_MAX_BLOCK] = {0};
    for (int i = 0; i < FRAMES; i += PX_MAX_BLOCK) px_engine_process(&engine, silence, out + i, PX_MAX_BLOCK);
    check(!engine.harm.note && !engine.harm.gain, "silence releases both tracked voices");

    q[2] = 0; q[0] = 100;
    render(p, 48, 1);
    check(amplitude(hz(72)) > 0.05, "fixed shift up two octaves");
    q[2] = 16; q[3] = 0; q[0] = (uint8_t)px_harm_value_v43(0, 65); q[4] = 100;
    render(p, 48, 1);
    check(amplitude(hz(52)) > 0.03 && amplitude(hz(72)) > 0.03, "tracked voice two shifts up two octaves");

    *px_param_slot(&p, PX_B_PITCH, PX_HARM_GLIDE) = 100;
    render(p, 48, 1);
    check(!engine.harm_glide.remaining[0] && !engine.harm_glide.remaining[1], "first detected note starts in tune");
    /* C -> high E -> C reverses the third before its ramp is complete.
     * Voice 2 stays two octaves above the input through both transitions. */
    double phase = 0;
    float octave = engine.ps_inc[1], initial = engine.ps_inc[0];
    for (int segment = 0; segment < 2; segment++) {
        int note = segment ? 48 : 64;
        int blocks = segment ? 480 : 120;
        for (int i = 0; i < blocks; i++) {
            float before = engine.ps_inc[0], in[PX_MAX_BLOCK];
            for (int k = 0; k < PX_MAX_BLOCK; k++) {
                phase += hz(note) * 6.283185307179586 / RATE;
                in[k] = (float)(0.13 * sin(phase));
            }
            px_engine_process(&engine, in, out, PX_MAX_BLOCK);
            check(fabsf(engine.ps_inc[0] - before) < 0.000003f, "third slews without a pitch jump");
            check(engine.ps_inc[1] == octave, "input octave changes do not move the octave shifter");
        }
        check(engine.harm.note == note, "glide follows detected note");
        if (!segment) check(engine.ps_inc[0] > initial && engine.harm_glide.remaining[0] > 0,
                            "third is partway to its new interval");
    }
    check(engine.ps_inc[0] == initial && !engine.harm_glide.remaining[0], "reversed glide reaches target");
    *px_param_slot(&p, PX_B_PITCH, PX_HARM_TRACKING) = 100;
    bass_phrase(&p, 23, 23, 0, 0);  /* open B0, second harmonic dominates */
    bass_phrase(&p, 28, 28, 1, 0);  /* soft open E1 */
    bass_phrase(&p, 23, 26, 0, 0);  /* fretless slide B0 to D1 */
    bass_phrase(&p, 31, 31, 1, 1);  /* vibrato within one semitone */
    if (!failures) puts("harmonizer tests passed");
    return failures != 0;
}
