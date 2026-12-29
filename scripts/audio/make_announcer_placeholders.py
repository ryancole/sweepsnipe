# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "scipy"]
# ///
"""Makes stand-ins for the announcer's lines: a short run of notes for each, for scripts/editor/import_announcer.py.

    uv run --script scripts/audio/make_announcer_placeholders.py [folder]

They only have to be told apart until there's a voice. Its files take the same names, S_Announcer<Announcement><take>.wav,
and are imported the same way. Without a folder this writes src/SweepSnipe/Saved/Announcer.
"""
import os
import sys

import numpy as np
from scipy.io import wavfile

RATE = 48000
NOTE = 0.13
TAKES = 2
# RMS of the loudest 100 ms, dB. The rifle's report is at -7, and a line comes out of its tail (AnnouncerDelaySeconds).
LEVEL = -9.0

# Semitones above A3. More special ones are longer and climb higher.
LINES = {
    "Stuck": (12, 12),
    "Headshot": (7, 12),
    "RocketKill": (0, 0, 7),
    "LongShot": (0, 7, 14),
    "Backstab": (12, 6, 0),
    "StuckKill": (12, 12, 16, 19),
    "Streak": (0, 4, 7, 12, 16),
    "NoScope": (7, 7, 14),
    "Duel": (0, 12),
    "MatchPoint": (0, 0, 12),
}


def note(semitones, seconds):
    t = np.arange(round(seconds * RATE)) / RATE
    hz = 220.0 * 2.0 ** (semitones / 12.0)
    tone = sum(np.sin(2 * np.pi * hz * k * t) / k ** 1.5 for k in range(1, 7))
    return tone * np.minimum(1.0, t / 0.005) * np.exp(-t / (seconds * 0.5)) * np.minimum(1.0, (seconds - t) / 0.02)


def main():
    saved = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "src", "SweepSnipe", "Saved")
    folder = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(saved, "Announcer")
    os.makedirs(folder, exist_ok=True)
    for name, notes in LINES.items():
        for take in range(1, TAKES + 1):
            shift = 2 * (take - 1)  # So one can hear which take it is.
            line = np.concatenate([note(n + shift, NOTE if i < len(notes) - 1 else 2.5 * NOTE) for i, n in enumerate(notes)])
            window = RATE // 10
            loudest = max(np.sqrt(np.mean(line[i:i + window] ** 2)) for i in range(0, len(line) - window, window // 4))
            line *= 10 ** (LEVEL / 20) / loudest
            if np.abs(line).max() >= 1.0:
                raise SystemExit(f"{name} clips")
            wavfile.write(os.path.join(folder, f"S_Announcer{name}{take}.wav"), RATE, np.round(np.column_stack([line, line]) * 32767).astype(np.int16))  # The engine halves mono.
            print(f"S_Announcer{name}{take}: {len(line) / RATE:.2f} s")


main()
