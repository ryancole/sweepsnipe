# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "scipy"]
# ///
"""The footsteps the game makes while playing, on each surface, against the recorded ones they took over from and each other.

    uv run --script scripts/audio/check_footsteps.py

Run the test SweepSnipe.Audio.Footsteps first: it leaves some in Saved/Footsteps. Every one must stand out of the ambience as
make_ambience.py demands, and nine in ten as much as the faintest of the six recorded ones did. And nobody may be easier or harder to
hear for where they walk: on every map, in the open and behind a wall, a surface's steps stand out as stone's do, within EVEN dB.
"""
import glob
import os

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfilt

from make_ambience import FAR_STEP, MARGIN, MARGIN_ABOVE_THUMP, OCTAVES, RATE, STEP_GAIN, db, loudness

SURFACES = ("Stone", "Metal", "Wood", "Earth")
EVEN = 1.5
WALL_HZ, WALL_GAIN = 1500.0, 0.7  # What a wall does to a sound: set_occlusion.py.


def levels(pattern, wall=False):
    found = []
    for path in sorted(glob.glob(pattern)):
        rate, sound = wavfile.read(path)
        sound = sound / 32768.0
        if wall:
            sound = sosfilt(butter(2, WALL_HZ, "lowpass", fs=rate, output="sos"), sound, axis=0) * WALL_GAIN
        found.append([db(loudness(sound, rate, hz).max() * STEP_GAIN) for hz in OCTAVES])
    if not found:
        raise SystemExit(f"Nothing at {pattern}")
    return np.array(found)


def main():
    saved = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "src", "SweepSnipe", "Saved")
    recorded = levels(os.path.join(saved, "PlaceholderAudio", "S_Footstep*.wav"))
    made = {wall: {name: levels(os.path.join(saved, "Footsteps", f"{name}[0-9]*.wav"), wall) for name in SURFACES} for wall in (False, True)}
    print(f"A footstep at {FAR_STEP:.0f} m, dB in the octaves {OCTAVES}:")
    for name, found in (("recorded", recorded), *made[False].items()):
        print(f"  {name:9} {len(found):2} of them, average {np.round(found.mean(axis=0), 1)}, give or take {np.round(found.std(axis=0), 1)}")
    good = True
    say = lambda both: f"{both[0]:5.1f} ({both[1]:4.1f})"
    print("They stand out of the bed by, and without their thump. The middle one of them, against stone's, in the open and behind a wall:")
    for path in sorted(glob.glob(os.path.join(saved, "Ambience", "S_*Bed.wav"))):
        rate, bed = wavfile.read(path)
        under = np.array([db(np.percentile(loudness(bed / 32768.0, rate, hz), 95)) for hz in OCTAVES])
        margins = lambda found: np.stack([(found - under).max(axis=1), (found - under)[:, 1:].max(axis=1)], axis=1)
        least = margins(recorded).min(axis=0)
        print(f"  {os.path.basename(path)[2:-7]}: the faintest recorded {say(least)}")
        for name in SURFACES:
            open_air = margins(made[False][name])
            faintest, tenth = open_air.min(axis=0), np.percentile(open_air, 10, axis=0)
            off = [np.median(margins(made[wall][name]), axis=0) - np.median(margins(made[wall]["Stone"]), axis=0) for wall in (False, True)]
            enough = np.all(faintest >= (MARGIN, MARGIN_ABOVE_THUMP)) and np.all(tenth >= least - 0.5)
            even = np.abs(off).max() <= EVEN
            good &= bool(enough and even)
            print(f"    {name:6} 1 in 10 is under {say(tenth)}, the faintest {say(faintest)}, against stone {say(off[0])}, {say(off[1])}{'' if enough else '  TOO LITTLE'}{'' if even else '  UNEVEN'}")
    if not good:
        raise SystemExit("Some are too easy or too hard to hear")


if __name__ == "__main__":
    main()
