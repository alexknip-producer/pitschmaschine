# pitschmaschine 54.2

RUSSIAN RAT adds up to 15 dB of pre-clipping gain at maximum SUSTAIN. FILTER now gets brighter clockwise. For the previous brightness in a saved preset, set FILTER to 100 minus its old value. TUBE DRIVER adds up to 16 dB at maximum DRIVE ahead of the Guitarix multiband nonlinearity. Both keep the original input gain at minimum. Each model trims its processed output according to the knob position before the Dry/Wet mix. The demo bank uses the new level and filter calibration.

## Loudness relative to KLON

The production C engine rendered the five bundled guitar DI recordings at the project's pedal input scale (0.15). Each preset had only DRIVE active, with gain, tone and level at 50 and the two parallel drives at 100% wet. The table shows the mean difference in integrated loudness across the recordings. Positive values are louder than KLON.

| Model | 54.1, guitar | 54.2, guitar | 54.2, synthetic bass |
| --- | ---: | ---: | ---: |
| RUSSIAN RAT | +26.8 LU | −1.1 LU | +1.2 LU |
| TUBE DRIVER | +15.7 LU | −1.3 LU | +3.3 LU |

At maximum drive, a quiet 220 Hz sine (−54 dBFS peak) produced more harmonics relative to the fundamental. THD rose from −13.9 to −8.3 dBc for RAT and from −35.0 to −26.8 dBc for Tube Driver. At 0% MIX both still pass the dry input at unity. Run the comparison with `python3 tests/analog/drive_levels.py`.

## MISTRESS

The input now feeds the flanger directly. Removing the 300 Hz high-pass restored the low B fundamental at 30.87 Hz. With MATRIX on, RANGE and COLOR at zero, MIX at 100% and VOLUME at 0 dB, the measured gain went from −39.58 to −0.06 dB. RANGE and COLOR still shape the comb response, including at bass frequencies.

The BlackBox image is 643,984 bytes (944 bytes of flash free). Main RAM has 96 bytes free, the RAM-code region 72 bytes. Audio measurements were made on the build host. No physical BlackBox was available.
