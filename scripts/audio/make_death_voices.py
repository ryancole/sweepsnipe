# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "scipy"]
# ///
"""Has Qwen3-TTS make up the cries of dying players, to pick from and finish in monody.

    uv run --script scripts/audio/make_death_voices.py [folder]

Needs the voice design server: see etc/design/announcer.md. Without a folder this writes src/SweepSnipe/Saved/DeathVoice/Raw:
<kind>_<voice>_<text>_<take>.wav, and prints what each is like, as many takes come out as speech or too long. Describe only
invented voices, never a real person's or another game's, and never clone one from a recording of those.
"""
import os
import sys
from concurrent.futures import ThreadPoolExecutor

import numpy as np

from make_announcer_samples import RATE, design, finish, write

VOICES = {
    "gruff": "A man in his forties with a low, rough, gravelly baritone voice.",
    "young": "A fit man in his late twenties with a firm mid-range voice, slightly hoarse.",
    "heavy": "A big, heavyset man in his thirties with a deep, chesty bass voice.",
}
# By kind: how it's performed, what's said, and the shortest and longest that will do, in seconds.
KINDS = {
    "Death": (" He is a soldier hit by a bullet: one short, sudden, involuntary grunt of pain, the air knocked out of him, from the chest. Not words, not acting, no talking. Dry close recording.",
        {"ugh": "Ugh!", "argh": "Aargh!", "hngh": "Hnngh!", "uhh": "Uhh...", "gah": "Gah!"}, 0.2, 1.2),
    "Fall": (" He is a soldier falling from a great height: one long, desperate, full-throated scream of terror that goes on and on, then fades. Not words, no talking. Dry recording.",
        {"aah": "Aaaaaaaaaaaah!", "noo": "Waaaaaaaaaaah!", "ooh": "Uwaaaaaaaaargh!"}, 1.2, 3.5),
}
TAKES = (1, 2, 3)


def make(job):
    kind, voice, name, take = job
    manner, texts, shortest, longest = KINDS[kind]
    label = f"{kind}_{voice}_{name}_{take}"
    try:
        sound = finish(design(texts[name], VOICES[voice] + manner, take))
    except Exception as error:
        return label, None, f"failed: {error}"
    seconds = len(sound) / RATE
    # How much of it is pitched, and at what pitch.
    size = RATE // 25
    pitches = []
    for start in range(0, len(sound) - size, size // 2):
        part = sound[start:start + size] * np.hanning(size)
        alike = np.fft.irfft(np.abs(np.fft.rfft(part, 2 * size)) ** 2)[:size]
        low, high = RATE // 700, RATE // 60
        lag = low + int(np.argmax(alike[low:high]))
        if alike[0] > 0 and alike[lag] > 0.4 * alike[0]:
            pitches.append(RATE / lag)
    pitch = f"{np.median(pitches):.0f} Hz" if pitches else "none"
    fits = "ok" if shortest <= seconds <= longest else "LENGTH"
    return label, sound, f"{seconds:.2f} s, pitch {pitch}, {fits}"


def main():
    saved = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "src", "SweepSnipe", "Saved")
    folder = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(saved, "DeathVoice", "Raw")
    os.makedirs(folder, exist_ok=True)
    jobs = [(kind, voice, name, take) for kind, (_, texts, _, _) in KINDS.items() for voice in VOICES for name in texts for take in TAKES]
    with ThreadPoolExecutor(4) as pool:
        for label, sound, told in pool.map(make, jobs):
            if sound is not None:
                write(os.path.join(folder, f"{label}.wav"), sound)
            print(f"{label}: {told}", flush=True)


if __name__ == "__main__":
    main()
