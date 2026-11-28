# pitschmaschine 54.1

The display follows the Ettorebox beta 54 baseline. The USB updater uses the next sequential identity, BlackBox_961 or PocketX_961. Select a model in DRIVE or MOD on the pedal or in the web editor.

| Block | Model | Controls |
| --- | --- | --- |
| DRIVE | RUSSIAN RAT | SUSTAIN, FILTER, LEVEL, MIX |
| DRIVE | TUBE DRIVER | DRIVE, TONE, LEVEL, MIX |
| MOD | MISTRESS | RATE, RANGE, COLOR, MATRIX, MIX, VOLUME |

Import the bank in the editor's Presets section. RAT LEAD and RAT LOW B demonstrate the filter, TUBE EDGE and TUBE BASS demonstrate the parallel tube circuit, and MIST SWEEP and MIST MATRIX demonstrate the moving and static comb. [Six demo sounds](analog-presets.json)

Both drives default to 100% wet. LEVEL precedes the linear crossfade. At zero MIX the drive block returns its input at unity. Mistress defaults to full effect and 0 dB. Its sixth control uses the spare fifth DRIVE byte (MIDI CC 76). The five existing wire parameters per block, preset layout and existing model IDs are preserved.

## Circuit adaptations

- **RUSSIAN RAT.** Pocket-Onyx's two rational diode shapers with first-order ADAA run at 176.4 kHz through the engine's half-band stages. The input low cut is 20 Hz. The Tall Font's 0.1 µF coupling, 12 kΩ collector and 390 Ω emitter resistors motivate the bass voicing and stage gain. The nominal 470 kΩ and 500 pF feedback network gives a 677 Hz interstage pole. Transistor loading, the silicon diode knee and the sustain range are approximations. The output RC replaces the Muff's split tone network. A 10%-at-midpoint audio taper sweeps 1.5–101.5 kΩ into 3.3 nF, approximately 32.2 kHz down to 475 Hz. This pole runs at 4× before decimation. [Tall Font schematic](https://www.bigmuffpage.com/Big_Muff_Pi_versions_schematics_part3.html) · [RAT filter](https://www.electrosmash.com/proco-rat)
- **TUBE DRIVER.** Both 200-point asymmetric tables, their interpolation, crossover branches and original tone and volume transfer functions come from Guitarix. At 44.1 kHz the fifth-order input denominator factors into five real poles. The port uses five first-order sections with three high-pass zeros and two low-pass zeros. Input coefficients are precomputed for the 101 DRIVE settings. Parameter edits slew to their targets. The firmware runs this model at the donor's base sample rate. A loud 5 kHz sine can produce audible alias products. The original volume law also leaves residual output at its minimum.
- **MISTRESS.** The integer feedback tap and fractional feedforward tap read the same 512-sample region of the existing MOD buffer. The 300 Hz high-pass and 6 kHz low-pass are second-order Butterworth sections. The triangle runs at 0.067–8 Hz with width 0.05–1. MATRIX stops the oscillator and sets delay directly from RANGE. Full effect includes the direct comb node plus its delayed tap, scaled by 0.5. The tanh is removed. VOLUME follows the crossfade and slews between gains from −12 to +6 dB.

## Measurements

These are host tests of the C engine at 44.1 kHz. The Tube Driver comparison used the pinned donor in double precision with settled controls. A 31 Hz plus 329 Hz input gave relative RMS error from −85.7 to −67.7 dB across 27 combinations of DRIVE, TONE and LEVEL at full MIX.

Both drives matched the linear dry/wet equation at 0, 25, 50, 75 and 100% on B0, E1 and E2. With maximum gain, middle tone/filter and level, the 50% mix relative to the louder weighted branch measured +0.88/+0.93/+1.00 dB for RAT and +2.61/+4.34/−1.15 dB for Tube Driver respectively. The small-signal impulse peaks landed at samples 5 and 6. The dry path carries zero added delay. Tube Driver retains the donor's frequency-dependent phase. At low drive the wet fundamental at 82 Hz can be nearly opposite in phase to dry (174°), so matching branch amplitudes there can produce a narrow cancellation. A fixed polarity flip or broadband delay would spoil alignment elsewhere.

| Model | THD at 1 kHz | Third-order IM at 1 + 1.2 kHz | Folded odd harmonics of 5 kHz |
| --- | ---: | ---: | ---: |
| RUSSIAN RAT | −15.5 dBc | −7.0 dBc | −71.8 dBc |
| TUBE DRIVER | −10.7 dBc | −6.8 dBc | −17.6 dBc |
| MISTRESS, static matrix | −154.5 dBc | −134.3 dBc | −150.8 dBc |

Each tone had peak amplitude 0.12. Drive settings were 75/50/35/100. Mistress settings were 0/50/75/ON/100/0 dB. With COLOR and VOLUME at maximum, a 20× input change produced a 20× output change within 0.001, including an output peak of 2.13. The effect bus is float32. Subsequent effects, converters and the final output protection retain their existing limits.

The BlackBox image occupies 644,060 of 644,928 flash bytes. The linker reports 128 bytes available in main RAM, 236 in the pool and 8 in the RAM-code region. Tube Driver reuses DRIVE filter storage. Mistress reuses MOD delay storage. The 192-byte pad search workspace moved to main RAM. No heap allocation occurs in any audio loop.

On the build host, the slowest of 40 one-second renders used 3.62 ms of thread CPU time for RAT, 2.45 ms for Tube Driver and 0.66 ms for Mistress. These are host throughput measurements. Peak callback load, click audibility, playing feel and stability on a physical BlackBox remain unverified. The pedal's DSP diagnostics can measure load for a particular chain.

To reproduce the numerical comparisons, compile `tests/analog/render.c` with `firmware/px_math.c`, `-O2 -DPX_OWN_FX=1 -fPIC -shared -lm`. Compile `tests/analog/reference.cpp` with `-O2 -fPIC -shared` and the pinned Guitarix dsp directory on the include path. Pass the two shared-library paths in that order to `python tests/analog/measure.py`. The program also exercises the parameter corners, several frequencies and filter settings, full-engine processing, and control changes. [Source credits and licences](../NOTICE.md)
