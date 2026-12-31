# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "scipy", "soundfile"]
# ///
"""Cuts monody's render of the death cries into one file each, for scripts/editor/import_effects.py.

    uv run --script scripts/audio/cut_death_cries.py <render.wav> <folder>

They're the best of make_death_voices.py's, made deeper and rougher in monody, at 60 bpm, so a beat is a second. All are made
as loud as the body hit's placeholder. Writes <folder>/<sound>_<number>.wav: 48 kHz, mono.
"""
import os
import sys

import numpy as np
import soundfile

from mix_effects import OLD, PEAK, RATE, loudness

# By sound: where each starts in the render, the most it may last and how long it fades at the end, in seconds.
SOUNDS = {
    "S_DeathCry": ((12, 14, 16, 18, 20, 22), 1.25, 0.05),
    "S_FallScream": ((26, 31, 36), 3.5, 0.4),
}


def main():
    render, rate = soundfile.read(sys.argv[1], always_2d=True)
    assert rate == RATE
    render = render.mean(axis=1)
    os.makedirs(sys.argv[2], exist_ok=True)
    target = loudness(*soundfile.read(os.path.join(OLD, "S_BodyHit.wav")))
    for name, (starts, longest, fade) in SOUNDS.items():
        for number, start in enumerate(starts, 1):
            sound = render[start * RATE:int((start + longest) * RATE)].copy()
            sound = sound[:np.flatnonzero(np.abs(sound) > 10 ** (-45 / 20) * np.abs(sound).max())[-1] + 1]
            fading = int(fade * RATE)
            sound[-fading:] *= np.linspace(1, 0, fading) ** 2
            sound *= min(target / loudness(sound), PEAK / np.abs(sound).max())
            soundfile.write(os.path.join(sys.argv[2], f"{name}_{number}.wav"), sound, RATE, subtype="PCM_16")
            quiet = 20 * np.log10(loudness(sound) / target)
            print(f"{name}_{number}: {len(sound) / RATE:.2f} s, peak {np.abs(sound).max():.2f}, {quiet:+.1f} dB against the target")


if __name__ == "__main__":
    main()
