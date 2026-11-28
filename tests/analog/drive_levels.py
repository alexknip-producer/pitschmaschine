"""Compare the two parallel drives with KLON using the project's 44.1 kHz DI loops."""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

import numpy as np
from scipy.io.wavfile import write

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from calib_levels import lufs


def render_level(exe, wav, out, model, drive):
    args = [str(exe), str(wav), str(out), "4", str(model), str(drive), "50", "50", "100", "0"]
    subprocess.run(args, check=True)
    return lufs(np.fromfile(out, np.float32).astype(float))


def bass_fixture(path):
    t = np.arange(44100) / 44100
    env = np.exp(-2*t) * np.minimum(t*150, 1)
    notes = [env * sum(np.sin(2*np.pi*f*h*t) / h**1.4 for h in range(1, 13))
             for f in [30.87, 41.20, 55, 73.4]]
    bass = np.concatenate(notes)
    write(path, 44100, (32766*bass/max(abs(bass))).astype(np.int16))


with TemporaryDirectory() as temp:
    work = Path(temp)
    exe = work / "chain"
    subprocess.run(["cc", "-O2", "-DPX_OWN_FX=1", "-Iengine", "tests/engine/chain.c",
                    "engine/px_dsp.c", "firmware/px_math.c", "-lm", "-o", str(exe)],
                   cwd=ROOT, check=True)
    bass = work / "bass.wav"
    bass_fixture(bass)
    recordings = sorted((ROOT / "assets" / "loops").glob("*.wav"))
    assert len(recordings) == 5
    for drive in [0, 25, 50, 75, 100]:
        levels = np.array([[render_level(exe, wav, work/"render.f32", model, drive)
                            for model in [1, 5, 6]] for wav in [*recordings, bass]])
        delta = levels[:, 1:] - levels[:, :1]
        guitar = delta[:-1].mean(axis=0)
        print(f"DRIVE {drive}: mean guitar and synthetic bass LU vs KLON", guitar, delta[-1])
        assert np.all(abs(guitar) < 3) and np.all(abs(delta[-1]) < 5)
