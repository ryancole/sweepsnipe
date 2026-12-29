# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "scipy", "soundfile"]
# ///
"""Builds sound effects out of the best of make_effect_candidates.py's raw material, a few versions of each to pick from.

    uv run --script scripts/audio/mix_effects.py <candidates folder> <folder> [S_Headshot ...]

Each version is a list of hits cut from the candidates, placed in time and mixed. They're made about as loud as the sounds they
replace, where those are found in src/SweepSnipe/Saved/PlaceholderAudio. Writes <folder>/<sound>_<version>.wav: 48 kHz, mono.
"""
import os
import sys
from dataclasses import dataclass

import numpy as np
import soundfile
from scipy.signal import butter, resample_poly, sosfilt

RATE = 48000
PEAK = 0.95
OLD = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "src", "SweepSnipe", "Saved", "PlaceholderAudio")


@dataclass
class Hit:
    """Part of a candidate: from just before the hit nearest `at` seconds, to `tail` seconds after it."""
    source: str
    at: float
    # Where the hit goes in the mix, in seconds.
    time: float = 0.0
    db: float = 0.0
    tail: float = 0.25
    # Seconds in which it dies away, on top of its own decay. 0 leaves it alone.
    decay: float = 0.0
    low_cut: float = 40.0
    # The model leaves steady whistles at 14 and 16 kHz in some sounds.
    high_cut: float = 12500.0
    # Played faster (higher) or slower.
    speed: float = 1.0


# The reload's times are its animation's keys (Player/ReloadAnimation.cpp, 1.3 s) stretched to ReloadSeconds, 2.5 s: the handle
# lifted, the bolt back, the magazine freed and out, the fresh one touching and locking, the bolt starting forward and home.
LIFT, BACK, FREED, OUT, TOUCH, LOCK, FORWARD, HOME = (key * 2.5 / 1.3 for key in (0.13, 0.24, 0.30, 0.37, 0.65, 0.76, 0.87, 0.95))


def weight(time, db):
    """Goes under the hard stops."""
    return Hit("HeadThump_05", 0.09, time, db, tail=0.12, low_cut=80, high_cut=600, speed=1.5)


MIXES = {
    "S_ShieldBreak": [
        # Glass: the shatter leads.
        [Hit("ShieldShatter_07", 0.01, 0, 0, 1.1, 0.40, 120), Hit("ShieldArc_03", 0.03, 0, -5, 0.6, 0.15, 200), Hit("ShieldCollapse_03", 0.02, 0, -8, 0.9, 0.30)],
        # Electric: the discharge leads.
        [Hit("ShieldArc_01", 0.06, 0, 0, 1.0, 0.30, 60), Hit("ShieldShatter_03", 0.03, 0.01, -5, 1.1, 0.35, 300), Hit("ShieldCollapse_07", 0.10, 0, -8, 0.8, 0.25)],
        # Heavy: the field falling in leads.
        [Hit("ShieldCollapse_04", 0.0, 0, 0, 1.1, 0.40), Hit("ShieldShatter_01", 0.06, 0, -4, 1.0, 0.30, 300), Hit("ShieldArc_06", 0.15, 0, -4, 0.5, 0.12, 200)],
    ],
    "S_Headshot": [
        # Crack: a sharp break over a thud.
        [Hit("HeadCrack_04", 0.94, 0, 0, 0.25, 0, 150), Hit("HeadMetal_00", 0.0, 0, -9, 0.3, 0.07, 500), Hit("HeadThump_05", 0.09, 0.002, -4, 0.25)],
        # Metal: the helmet rings.
        [Hit("HeadMetal_02", 0.0, 0, 0, 0.4, 0.12, 300), Hit("HeadCrack_02", 0.91, 0, -2, 0.25, 0, 200), Hit("HeadThump_03", 0.02, 0.002, -4, 0.3)],
        # Heavy: mostly weight.
        [Hit("HeadCrack_03", 0.30, 0, 0, 0.3), Hit("HeadMetal_07", 0.0, 0, -8, 0.25, 0.06, 500), Hit("HeadThump_00", 0.0, 0.002, -2, 0.3)],
    ],
    "S_RifleReload": [
        # Crisp.
        [
            Hit("BoltOpen_03", 0.32, LIFT, -8, 0.18), Hit("BoltOpen_03", 0.65, BACK, -2),
            Hit("MagazineOut_00", 0.09, FREED, -7, 0.18), Hit("MagazineOut_00", 0.36, OUT, -10, 0.12),
            Hit("MagazineIn_00", 0.36, TOUCH, -9, 0.12), Hit("MagazineIn_00", 0.52, LOCK, 0), weight(LOCK, -8),
            Hit("BoltClose_03", 0.32, FORWARD, -8, 0.18), Hit("BoltClose_03", 0.64, HOME, 0), weight(HOME, -6),
        ],
        # Heavy.
        [
            Hit("BoltOpen_04", 0.58, LIFT, -8, 0.18), Hit("BoltOpen_05", 0.59, BACK, -2), weight(BACK, -9),
            Hit("MagazineOut_05", 0.19, FREED, -6, 0.2), Hit("MagazineOut_04", 0.59, OUT, -12, 0.15),
            Hit("MagazineIn_05", 0.19, TOUCH, -9, 0.15), Hit("MagazineIn_05", 0.59, LOCK, 0, 0.35), weight(LOCK, -4),
            Hit("BoltClose_05", 0.19, FORWARD, -9, 0.15), Hit("BoltClose_05", 0.59, HOME, 0, 0.4), weight(HOME, -3),
        ],
        # Busy: more small parts moving.
        [
            Hit("BoltOpen_02", 0.12, LIFT, -7, 0.2), Hit("BoltOpen_02", 0.91, BACK - 0.10, -8, 0.09), Hit("BoltOpen_02", 1.05, BACK, -1, 0.3),
            Hit("MagazineOut_02", 0.12, FREED, -7, 0.2), Hit("MagazineOut_01", 0.42, OUT, -9, 0.2),
            Hit("MagazineIn_02", 0.91, TOUCH, -8, 0.12), Hit("MagazineIn_02", 1.05, LOCK, 0, 0.3), weight(LOCK, -7),
            Hit("BoltClose_02", 0.91, FORWARD, -6, 0.13), Hit("BoltClose_02", 1.05, HOME, 0, 0.35), weight(HOME, -6),
        ],
    ],
}


def cut(folder, hit):
    """The hit, at a peak of 1, and how many samples into it the hit comes."""
    sound, rate = soundfile.read(os.path.join(folder, f"{hit.source}.wav"))
    assert rate == RATE
    # The exact start: `at` is only good to a few milliseconds.
    near = max(0, int((hit.at - 0.015) * RATE))
    top = near + np.argmax(np.abs(sound[near:int((hit.at + 0.025) * RATE)]))
    before = max(0, top - int(0.008 * RATE))
    start = before + np.argmax(np.abs(sound[before:top + 1]) > 0.15 * abs(sound[top]))
    lead = min(start, int(0.002 * RATE))
    part = sound[start - lead:start + int(hit.tail * RATE)].copy()
    part = sosfilt(butter(2, hit.low_cut, "highpass", fs=RATE, output="sos"), part)
    part = sosfilt(butter(10, hit.high_cut, "lowpass", fs=RATE, output="sos"), part)
    if hit.decay:
        part *= np.exp(-np.arange(len(part)) / RATE / hit.decay)
    fade = min(len(part) // 3, int(0.08 * RATE))
    part[-fade:] *= np.linspace(1, 0, fade) ** 2
    if lead:
        part[:lead] *= np.linspace(0, 1, lead)
    if hit.speed != 1.0:
        part, lead = resample_poly(part, 100, round(100 * hit.speed)), int(lead / hit.speed)
    return part / np.abs(part).max(), lead


def loudness(sound, rate=RATE):
    """RMS of the loudest 50 ms, without the lows, which are felt more than heard."""
    power = sosfilt(butter(2, 150, "highpass", fs=rate, output="sos"), sound) ** 2
    window = min(rate // 20, len(sound))
    return np.sqrt(np.convolve(power, np.ones(window) / window, "valid").max())


def mix(folder, hits, target):
    parts = [(hit, *cut(folder, hit)) for hit in hits]
    offset = max(0, *(lead - int(hit.time * RATE) for hit, _, lead in parts))
    out = np.zeros(max(offset + int(hit.time * RATE) - lead + len(part) for hit, part, lead in parts))
    for hit, part, lead in parts:
        start = offset + int(hit.time * RATE) - lead
        out[start:start + len(part)] += part * 10 ** (hit.db / 20)
    out *= PEAK / np.abs(out).max()
    if target:
        # Never so much louder than it'd peak that it turns to distortion.
        out *= min(target / loudness(out), 10 ** (6 / 20))
    over = np.abs(out) > 0.6
    out[over] = np.sign(out[over]) * (0.6 + (PEAK - 0.6) * np.tanh((np.abs(out[over]) - 0.6) / (PEAK - 0.6)))
    return out


def main():
    candidates, folder = sys.argv[1:3]
    os.makedirs(folder, exist_ok=True)
    for name in sys.argv[3:] or MIXES:
        old = os.path.join(OLD, f"{name}.wav")
        target = loudness(*soundfile.read(old)) if os.path.exists(old) else None
        for version, hits in enumerate(MIXES[name], 1):
            sound = mix(candidates, hits, target)
            soundfile.write(os.path.join(folder, f"{name}_{version}.wav"), sound, RATE, subtype="PCM_16")
            against = f", {20 * np.log10(loudness(sound) / target):+.1f} dB against the old" if target else ""
            print(f"{name}_{version}: {len(sound) / RATE:.2f} s, peak {np.abs(sound).max():.2f}{against}")


if __name__ == "__main__":
    main()
