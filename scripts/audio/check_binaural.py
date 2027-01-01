# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "scipy"]
# ///
"""Whether footsteps are as easy to hear over the ambience with binaural sound as with the engine's panning.

    uv run --script scripts/audio/check_binaural.py

It puts the footsteps through the same library, with the same settings, as the BinauralAudio plugin does, from all round the
listener, and compares them with the ambience as make_ambience.py does: in the octave where the step is plainest. Unlike there,
each ear is by itself, with what really reaches it, and the better one counts. It fails if the faintest step is harder to hear
binaural than panned. Windows only. Needs the files make_ambience.py and create_placeholder_audio.py leave in Saved.
"""
import ctypes as C
import glob
import os

import numpy as np
from scipy.io import wavfile
from scipy.signal import resample_poly

from make_ambience import FAR_STEP, OCTAVES, RATE, STEP_GAIN, db, loudness

# As in BinauralSpatialization.cpp.
GAIN = 0.9
FRAMES = 1024
AVX2, RMS, BILINEAR = 3, 1, 1

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PROJECT = os.path.join(ROOT, "src", "SweepSnipe")
P, F = C.c_void_p, C.POINTER(C.c_float)


def struct(*fields):
    return type("Struct", (C.Structure,), {"_fields_": list(fields)})


Context = struct(("version", C.c_uint32), ("log", P), ("allocate", P), ("free", P), ("simd", C.c_int), ("flags", C.c_int))
Audio = struct(("rate", C.c_int32), ("frames", C.c_int32))
Hrtf = struct(("type", C.c_int), ("file", C.c_char_p), ("data", P), ("size", C.c_int), ("volume", C.c_float), ("norm", C.c_int))
Vector = struct(("x", C.c_float), ("y", C.c_float), ("z", C.c_float))
Effect = struct(("hrtf", P))
Params = struct(("direction", Vector), ("interpolation", C.c_int), ("blend", C.c_float), ("hrtf", P), ("delays", F))
Buffer = struct(("channels", C.c_int32), ("frames", C.c_int32), ("data", C.POINTER(F)))


class Head:
    def __init__(self):
        self.lib = C.CDLL(os.path.join(PROJECT, "Plugins", "BinauralAudio", "Source", "ThirdParty", "SteamAudio", "Win64", "phonon.dll"))
        self.context, self.hrtf, self.audio = P(), P(), Audio(RATE, FRAMES)
        self.call("iplContextCreate", C.byref(Context(4 << 16 | 8 << 8 | 1, None, None, None, AVX2, 0)), C.byref(self.context))
        self.call("iplHRTFCreate", self.context, C.byref(self.audio), C.byref(Hrtf(0, None, None, 0, 1.0, RMS)), C.byref(self.hrtf))

    def call(self, name, *args):
        if getattr(self.lib, name)(*args) != 0:
            raise SystemExit(f"{name} failed")

    def hear(self, sound, direction):
        """What each ear gets of a mono sound. direction: right, up, back."""
        effect = P()
        self.call("iplBinauralEffectCreate", self.context, C.byref(self.audio), C.byref(Effect(self.hrtf)), C.byref(effect))
        sound = np.concatenate([sound, np.zeros(FRAMES + -len(sound) % FRAMES)]).astype(np.float32)
        out = np.zeros((2, len(sound)), np.float32)
        params = Params(Vector(*direction), BILINEAR, 1.0, self.hrtf, None)
        for start in range(0, len(sound), FRAMES):
            ears = (F * 2)(*(out[ear, start:].ctypes.data_as(F) for ear in range(2)))
            mono = (F * 1)(sound[start:].ctypes.data_as(F))
            self.lib.iplBinauralEffectApply(effect, C.byref(params), C.byref(Buffer(1, FRAMES, mono)), C.byref(Buffer(2, FRAMES, ears)))
        self.lib.iplBinauralEffectRelease(C.byref(effect))
        return GAIN * out.T


def pan(sound, direction):
    """The engine's own, for two speakers: linear in the angle."""
    right, _, back = direction
    share = np.arcsin(np.clip(right / max(np.hypot(right, back), 1e-9), -1, 1)) / np.pi + 0.5
    return np.stack([(1 - share) * sound, share * sound], axis=1)


def octaves(sound, pick):
    """For each ear, the level in each octave."""
    return np.array([[pick(loudness(sound[:, ear], RATE, hz)) for hz in OCTAVES] for ear in range(2)])


def load(path):
    rate, sound = wavfile.read(path)
    return resample_poly(sound / 32768.0, RATE, rate, axis=0) if rate != RATE else sound / 32768.0


def main():
    saved = os.path.join(PROJECT, "Saved")
    steps = [load(path) for path in sorted(glob.glob(os.path.join(saved, "PlaceholderAudio", "S_Footstep*.wav")))]
    beds = {path: load(path) for path in sorted(glob.glob(os.path.join(saved, "Ambience", "S_*Bed.wav")))}
    if not steps or not beds:
        raise SystemExit("Run create_placeholder_audio.py in the editor and make_ambience.py first")
    head = Head()
    directions = {}
    for height in (-30, 0, 30):
        for turn in range(0, 360, 30):
            level = np.cos(np.radians(height))
            directions[turn, height] = (level * np.sin(np.radians(turn)), np.sin(np.radians(height)), -level * np.cos(np.radians(turn)))
    ways = {"panned": pan, "binaural": head.hear}
    heard = {way: {where: np.array([octaves(STEP_GAIN * turned(step, direction), np.max) for step in steps]) for where, direction in directions.items()}
             for way, turned in ways.items()}

    noise = 0.1 * np.random.default_rng(1).standard_normal(FRAMES * 40)
    power = {way: [(turned(noise, direction) ** 2).sum(axis=1).mean() for direction in directions.values()] for way, turned in ways.items()}
    print(f"Loudness of noise, both ears, binaural against panned: {10 * np.log10(np.mean(power['binaural']) / np.mean(power['panned'])):+.1f} dB")

    print(f"A footstep at {FAR_STEP:.0f} m against the bed, in the better ear and octave, dB (without its thump):")
    good = True
    for path, bed in beds.items():
        level = octaves(bed, lambda levels: np.percentile(levels, 95))
        line, worst = [], {}
        for way, places in heard.items():
            margins = {where: (db(steps_here) - db(level)) for where, steps_here in places.items()}
            faintest = {where: (margin.max(axis=(1, 2)).min(), margin[:, :, 1:].max(axis=(1, 2)).min()) for where, margin in margins.items()}
            at = min(faintest, key=lambda where: faintest[where][0])
            worst[way] = (faintest[at][0], min(value[1] for value in faintest.values()))
            average = np.mean([value[0] for value in faintest.values()])
            line.append(f"{way} {worst[way][0]:5.1f} ({worst[way][1]:5.1f}) at worst, from {at[0]} deg round and {at[1]} up, {average:5.1f} on average")
        enough = all(worst["binaural"][index] >= worst["panned"][index] - 0.1 for index in range(2))
        good &= bool(enough)
        print(f"  {os.path.basename(path)[2:-7]:9} {'; '.join(line)}{'' if enough else '  HARDER'}")
    if not good:
        raise SystemExit("Binaural footsteps are harder to hear")


if __name__ == "__main__":
    main()
