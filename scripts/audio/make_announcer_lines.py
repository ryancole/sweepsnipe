# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "scipy"]
# ///
"""Has Qwen3-TTS speak every one of the announcer's lines in one voice, for master_announcer.py.

    uv run --script scripts/audio/make_announcer_lines.py <voice.wav> <folder> [Headshot ...]

The voice is a recording that says REFERENCE_TEXT, such as one of make_announcer_samples.py's. It has to be an invented voice, or
one we may use. Needs the cloning model's server: see etc/design/announcer.md. Of several attempts at each line it keeps the one
whose length is right and whose pitch is nearest the recording's. Also writes All.wav, with every line it
made, to listen to. With names, it makes only those announcements'.
"""
import base64
import os
import sys

import numpy as np
from scipy.io import wavfile

from make_announcer_samples import RATE, finish, speak, write

REFERENCE_TEXT = "Headshot. Long shot. On a roll."
ATTEMPTS = 6
# Seconds a line should last, at least and at most.
SHORTEST, LONGEST = 0.35, 1.2

# By EAnnouncement: one text for each take.
LINES = {
    "Stuck": ("Stuck.", "Locked on."),
    "Headshot": ("Headshot.", "Clean hit."),
    "RocketKill": ("Direct hit.", "Blown apart."),
    "LongShot": ("Long shot.", "Out of nowhere."),
    "Backstab": ("Backstab.", "From behind."),
    "NoScope": ("No scope.", "From the hip."),
    "StuckKill": ("Sticky kill.", "Detonated."),
    "Streak": ("On a roll.", "Momentum."),
    # Said to everyone: the same words, spoken differently.
    "Duel": ("Duel.", "Duel."),
    "MatchPoint": ("Match point.", "Match point."),
}


def pitch(sound):
    """Hz: the middle of the voiced parts, or None."""
    size = RATE // 20
    found = []
    for i in range(0, len(sound) - size, size // 4):
        window = sound[i:i + size] * np.hanning(size)
        if np.sqrt(np.mean(window ** 2)) < 0.05:
            continue
        match = np.fft.irfft(np.abs(np.fft.rfft(window, 2 * size)) ** 2)
        lag = RATE // 400 + np.argmax(match[RATE // 400:RATE // 50])
        if match[lag] > 0.5 * match[0]:
            found.append(RATE / lag)
    return float(np.median(found)) if found else None


def main():
    voice, folder = sys.argv[1], os.path.abspath(sys.argv[2])
    os.makedirs(folder, exist_ok=True)
    with open(voice, "rb") as file:
        how = {"task_type": "Base", "ref_audio": "data:audio/wav;base64," + base64.b64encode(file.read()).decode(), "ref_text": REFERENCE_TEXT}
    rate, reference = wavfile.read(voice)
    if rate != RATE or reference.dtype != np.int16 or reference.ndim != 1:
        raise SystemExit("Expected a 48 kHz, 16-bit, mono recording")
    target = pitch(reference / 32768.0)
    print(f"The voice: {target:.0f} Hz")

    def misfit(sound):
        seconds = len(sound) / RATE
        hz = pitch(sound)
        off = abs(np.log2(hz / target)) if hz else 1.0  # Octaves.
        return off + 5.0 * max(0.0, SHORTEST - seconds, seconds - LONGEST)

    everything = []
    for name in sys.argv[3:] or LINES:
        texts = LINES[name]
        for take, text in enumerate(texts, 1):
            first = 1 + ATTEMPTS * (take - 1 if len(set(texts)) < len(texts) else 0)
            seeds = range(first, first + ATTEMPTS)
            best = min((finish(speak(text, seed, how)) for seed in seeds), key=misfit)
            write(os.path.join(folder, f"S_Announcer{name}{take}.wav"), best)
            everything += [best, np.zeros(RATE // 2)]
            print(f"S_Announcer{name}{take}: {text:16} {len(best) / RATE:.2f} s, {pitch(best) or 0:.0f} Hz", flush=True)
    write(os.path.join(folder, "All.wav"), np.concatenate(everything))


main()
