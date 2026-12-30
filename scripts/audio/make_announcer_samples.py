# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "scipy"]
# ///
"""Has Qwen3-TTS try out voices for the announcer, to pick one by ear.

    uv run --script scripts/audio/make_announcer_samples.py [folder]

Needs its server: see etc/design/announcer.md. Each voice says a few lines, in several takes. They're trimmed and made as
loud as the game's stand-ins (make_announcer_placeholders.py). Without a folder this writes src/SweepSnipe/Saved/AnnouncerSamples:
a WAV for each line, and one for each voice and take with all of its lines.
"""
import io
import json
import os
import sys
import urllib.request

import numpy as np
from scipy.io import wavfile
from scipy.signal import resample_poly

SERVER = "http://127.0.0.1:8091/v1/audio/speech"
RATE = 48000
# RMS of the loudest 100 ms, dB, and the highest peak.
LEVEL = -9.0
PEAK = 0.95

# Original voices: describe qualities, never a real person or another game's announcer.
VOICES = {
    # Austere and commanding.
    "Baritone": "An American man in his fifties with a deep, resonant low baritone, slightly gravelly, with natural chest resonance. Authoritative, austere and commanding. Neutral to serious, with restrained intensity: no hype, no cheerfulness, no shouting. Clear, precise, formal diction at a deliberate pace, strongly projected. Dry studio recording.",
    # Lower, slower and darker.
    "Bass": "A man in his sixties with a very deep, dark bass voice, weathered and heavy. Slow, grave and imposing, like a judge passing sentence. Low pitch throughout, calm power, falling intonation, never raised. Clear consonants. Dry studio recording.",
    # Clipped and cold.
    "Officer": "A man in his forties with a low, firm baritone, smooth rather than rough. A range officer calling results: clipped, cold, exact and unimpressed. Low, level pitch, short words with hard consonants, quiet authority, no excitement. Dry studio recording.",
}
# Full stops: exclamation marks make it shout.
LINES = {
    "Headshot": "Headshot.",
    "StuckKill": "Stuck.",
    "LongShot": "Long shot.",
    "Streak": "On a roll.",
}
TAKES = (1, 2, 3)


def design(text, voice, seed):
    """In a voice made from a description."""
    return speak(text, seed, {"task_type": "VoiceDesign", "instructions": voice})


def speak(text, seed, how):
    body = {"input": text, "language": "English", "response_format": "wav", "seed": seed, "max_new_tokens": 256, **how}
    request = urllib.request.Request(SERVER, json.dumps(body).encode(), {"Content-Type": "application/json"})
    with urllib.request.urlopen(request, timeout=300) as response:
        rate, sound = wavfile.read(io.BytesIO(response.read()))
    if sound.dtype.kind == "i":
        sound = sound / np.iinfo(sound.dtype).max
    if sound.ndim > 1:
        sound = sound.mean(axis=1)
    return resample_poly(sound, RATE, rate)


def finish(sound):
    """Without the silence around it, and as loud as the others."""
    window = RATE // 100
    level = np.sqrt(np.convolve(sound ** 2, np.ones(window) / window, "same"))
    heard = np.flatnonzero(level > level.max() * 10 ** (-35 / 20))
    sound = sound[max(0, heard[0] - RATE // 200):heard[-1] + RATE // 50].copy()
    fade = RATE // 100
    sound[-fade:] *= np.linspace(1, 0, fade)
    window = min(RATE // 10, len(sound))
    loudest = max(np.sqrt(np.mean(sound[i:i + window] ** 2)) for i in range(0, len(sound) - window + 1, max(1, window // 8)))
    sound *= 10 ** (LEVEL / 20) / loudest
    # Rounds off what would clip, and leaves the rest alone.
    over = np.abs(sound) > 0.6
    sound[over] = np.sign(sound[over]) * (0.6 + (PEAK - 0.6) * np.tanh((np.abs(sound[over]) - 0.6) / (PEAK - 0.6)))
    return sound


def write(path, sound):
    wavfile.write(path, RATE, np.round(sound * 32767).astype(np.int16))


def main():
    saved = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "src", "SweepSnipe", "Saved")
    folder = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(saved, "AnnouncerSamples")
    os.makedirs(folder, exist_ok=True)
    for name, voice in VOICES.items():
        for take in TAKES:
            reel = []
            for line, text in LINES.items():
                sound = finish(design(text, voice, take))
                write(os.path.join(folder, f"{name}{take}_{line}.wav"), sound)
                reel += [sound, np.zeros(RATE // 2)]
                print(f"{name}{take} {line}: {len(sound) / RATE:.2f} s", flush=True)
            write(os.path.join(folder, f"{name}{take}.wav"), np.concatenate(reel))


if __name__ == "__main__":
    main()
