# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "scipy"]
# ///
"""Makes the announcer's recorded lines cut through gunfire, for scripts/editor/import_announcer.py.

    uv run --script scripts/audio/master_announcer.py <folder of S_Announcer*.wav> [folder]

For any voice, whether make_announcer_lines.py's or an actor's. Less rumble and more of the consonants, compressed, and all equally
loud to the ear (K-weighted, as LUFS are), about as loud as the rifle's report at its start. In stereo, though both sides are the same:
the engine plays mono 2D sounds at half volume in each speaker. Without a second folder this writes src/SweepSnipe/Saved/Announcer.
"""
import glob
import os
import sys

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, lfilter, resample_poly, sosfilt

RATE = 48000
# LUFS of the loudest 300 ms. The report's first 300 ms are at -6.
LOUDNESS = -6.0
PEAK = 0.97


def loudness(sound):
    """LUFS of the loudest 300 ms, played by two speakers."""
    k = lfilter([1.53512485958697, -2.69169618940638, 1.19839281085285], [1, -1.69065929318241, 0.73248077421585], sound)
    k = lfilter([1, -2, 1], [1, -1.99004745483398, 0.99007225036621], k)
    power = np.concatenate([[0.0], np.cumsum(k ** 2)])
    window = min(len(k), round(0.3 * RATE))
    return -0.691 + 10 * np.log10(2 * np.max(power[window:] - power[:-window]) / window)


def equalize(sound):
    sound = sosfilt(butter(2, 85, "high", fs=RATE, output="sos"), sound)
    # 7 dB more from 1.5 kHz up, where words are told apart.
    return sound + (10 ** (7 / 20) - 1) * sosfilt(butter(1, 1500, "high", fs=RATE, output="sos"), sound)


def compress(sound, threshold=-24.0, ratio=3.0):
    """Brings the quiet ends of words up to their beginnings."""
    rise, fall = np.exp(-1 / (0.003 * RATE)), np.exp(-1 / (0.08 * RATE))
    level = np.empty(len(sound))
    now = 0.0
    for i, power in enumerate(sound ** 2):
        keep = rise if power > now else fall
        now = keep * now + (1 - keep) * power
        level[i] = now
    over = np.maximum(0.0, 10 * np.log10(level + 1e-10) - threshold)
    return sound * 10 ** (-over * (1 - 1 / ratio) / 20)


def master(sound):
    sound = compress(equalize(sound / np.abs(sound).max()))
    # Rounding the peaks off makes it quieter again, so this takes a few rounds.
    gain = 1.0
    for _ in range(30):
        result = PEAK * np.tanh(gain * sound / PEAK)
        missing = LOUDNESS - loudness(result)
        if abs(missing) < 0.05:
            return result
        gain *= 10 ** (missing / 20)
    raise SystemExit("Can't be made that loud")


def main():
    saved = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "src", "SweepSnipe", "Saved")
    folder = os.path.abspath(sys.argv[2]) if len(sys.argv) > 2 else os.path.join(saved, "Announcer")
    files = sorted(glob.glob(os.path.join(sys.argv[1], "S_Announcer*.wav")))
    if not files or os.path.abspath(sys.argv[1]) == folder:
        raise SystemExit("Expected a folder of S_Announcer*.wav, other than the one to write to")
    os.makedirs(folder, exist_ok=True)
    for path in files:
        rate, sound = wavfile.read(path)
        if sound.dtype.kind == "i":
            sound = sound / np.iinfo(sound.dtype).max
        if sound.ndim > 1:
            sound = sound.mean(axis=1)
        sound = resample_poly(sound, RATE, rate) if rate != RATE else sound
        before, sound = loudness(sound), master(sound)
        wavfile.write(os.path.join(folder, os.path.basename(path)), RATE, np.round(np.column_stack([sound, sound]) * 32767).astype(np.int16))
        print(f"{os.path.basename(path)}: {before:.1f} to {loudness(sound):.1f} LUFS")


main()
