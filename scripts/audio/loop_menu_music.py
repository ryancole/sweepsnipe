# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "scipy"]
# ///
"""Turns monody's render of the main menu's music into a loop, for scripts/editor/import_menu_music.py.

    uv run --script scripts/audio/loop_menu_music.py <render.wav> [out.wav]

The music is made in monody (a DAW): 70 bars of 4/4 at 56 bpm. The project is etc/audio/MenuMusic.monody.json, exported
from monody with its audio inside; export it again after changing it. Its choir is recordings, made by make_chant.py. They
run on past the end, so the render holds what still rings then. That is added to the start, so the loop has no seam.
Without a second path it writes src/SweepSnipe/Saved/Music/S_MenuMusic.wav.
"""
import os
import sys

import numpy as np
from scipy.io import wavfile

SECONDS = 70 * 4 * 60.0 / 56.0
CEILING = 10.0 ** (-2.0 / 20.0)


def main():
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    path = os.path.abspath(sys.argv[2]) if len(sys.argv) > 2 else os.path.join(root, "src", "SweepSnipe", "Saved", "Music", "S_MenuMusic.wav")
    rate, sound = wavfile.read(sys.argv[1])
    if sound.dtype != np.float32 or sound.ndim != 2:
        raise SystemExit("Expected monody's render: 32-bit float, stereo")
    length = round(SECONDS * rate)
    tail = sound[length:].astype(np.float64)
    if not 0 < len(tail) < length:
        raise SystemExit(f"Nothing rings past {SECONDS:.0f} s: make a clip in the project longer than the music")
    left = 20.0 * np.log10(np.abs(tail[-rate // 10:]).max() + 1e-9)
    if left > -70.0:
        raise SystemExit(f"The render stops before the hall is silent ({left:.0f} dBFS left): make the clip longer")

    loop = sound[:length].astype(np.float64)
    loop[:len(tail)] += tail
    loop *= min(1.0, CEILING / np.abs(loop).max())
    dither = np.random.default_rng(3).triangular(-1, 0, 1, loop.shape)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    wavfile.write(path, rate, np.clip(np.round(loop * 32767.0 + dither), -32768, 32767).astype("<i2"))
    print(f"{path}: {length / rate:.1f} s, {len(tail) / rate:.1f} s of tail folded in, peak {20 * np.log10(np.abs(loop).max()):.1f} dBFS")


if __name__ == "__main__":
    main()
