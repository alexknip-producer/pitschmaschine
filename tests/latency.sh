#!/bin/sh
# The shipping BT engine options, plus the emulated worker for the LP test.
set -eu
cd "$(dirname "$0")/.."
out=build/test-latency
mkdir -p "$out"
cc=${CC:-cc}
fx="-DPX_OWN_FX=1 -DPX_RUNS=0 -DPXN_LEAN=1 -DPX_LOOP_GUARD=1 -DPX_DLY_SHORT=1"
for frames in 128 64; do
    "$cc" -O2 -DOP_AUDIO_FRAMES=$frames -Iengine -Ifirmware tests/test_dma_latency.c -o "$out/dma"
    "$out/dma"
done
flags="-DOP_AUDIO_FRAMES=64 -Iengine -Ifirmware"
"$cc" -O2 $flags $fx -c engine/px_dsp.c -o "$out/dsp.o"
for name in pipe_test wet_test bassout tails usbret; do
    "$cc" -O2 $flags $fx "tests/engine/$name.c" "$out/dsp.o" firmware/px_math.c -lm -o "$out/$name"
    "$out/$name"
done
"$cc" -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all $flags $fx -DPXN_EMUVEC tests/engine/lp_test.c firmware/px_math.c -lm -o "$out/lp"
"$out/lp"
"$cc" -O1 $flags $fx -DOP_LATENCY_DIAG=1 tests/engine/lp_stuck.c firmware/px_math.c -lm -o "$out/diag_stuck"
"$out/diag_stuck"
# Real host scheduling complements lp_test's deterministic simulated worker.
"$cc" -O2 -pthread $flags $fx tests/engine/lp_threads.c firmware/px_math.c -lm -o "$out/lp_threads"
"$out/lp_threads"
"$cc" -O1 $flags $fx -DOP_BT_AUDIO=1 -Ifirmware/bsp/chip -Wno-int-to-pointer-cast tests/test_usb_audio.c "$out/dsp.o" firmware/px_math.c -lm -o "$out/usb"
"$out/usb" > "$out/usb.log" || { cat "$out/usb.log"; exit 1; }
tail -1 "$out/usb.log"

for frames in 128 64; do
    "$cc" -O2 -fno-builtin -ffp-contract=off $fx -DPXN_KEEP=0x93u -DOP_AUDIO_FRAMES=$frames -Iengine \
        tests/engine/latency_render.c engine/px_dsp.c firmware/px_math.c -lm -o "$out/render"
    "$out/render" "$out/stereo-$frames.raw"
    "$out/render" "$out/rapid-$frames.raw" rapid
    if [ "${LATENCY_SOAK:-0}" = 1 ]; then "$out/render" "$out/soak-$frames.raw" soak; fi
done
if [ "${LATENCY_SOAK:-0}" = 1 ]; then
    cmp "$out/soak-128.raw" "$out/soak-64.raw"
    echo "120 seconds continuous all-on USER NAM + USER IR, stereo identical"
fi
cmp "$out/rapid-128.raw" "$out/rapid-64.raw"
echo "128 rapid all-on USER NAM and 1024-tap USER IR changes, stereo identical"
cmp "$out/stereo-128.raw" "$out/stereo-64.raw"
echo "12 all-on chains with model changes and tails, 786432 stereo frames identical"

if python3 -c 'import scipy.io.wavfile' 2>/dev/null; then
    python3 tests/test_latency_wav.py
else
    echo "WAV analyzer test skipped (needs NumPy and SciPy)"
fi
