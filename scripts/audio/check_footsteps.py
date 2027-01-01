# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "scipy"]
# ///
"""The footsteps the game makes while playing (MS_Footstep) against the recorded ones they took over from.

    uv run --script scripts/audio/check_footsteps.py

Run the test SweepSnipe.Audio.Footsteps first: it leaves some in Saved/Footsteps. Every one must stand out of the ambience as
make_ambience.py demands, and nine in ten as much as the faintest of the six recorded ones did.
"""
import glob
import os

import numpy as np
from scipy.io import wavfile

from make_ambience import FAR_STEP, MARGIN, MARGIN_ABOVE_THUMP, OCTAVES, RATE, STEP_GAIN, db, loudness


def levels(pattern):
    found = []
    for path in sorted(glob.glob(pattern)):
        rate, sound = wavfile.read(path)
        found.append([db(loudness(sound / 32768.0, rate, hz).max() * STEP_GAIN) for hz in OCTAVES])
    if not found:
        raise SystemExit(f"Nothing at {pattern}")
    return np.array(found)


def main():
    saved = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "src", "SweepSnipe", "Saved")
    kinds = {"recorded": levels(os.path.join(saved, "PlaceholderAudio", "S_Footstep*.wav")), "made": levels(os.path.join(saved, "Footsteps", "*.wav"))}
    print(f"A footstep at {FAR_STEP:.0f} m, dB in the octaves {OCTAVES}:")
    for name, found in kinds.items():
        print(f"  {name:9} {len(found):2} of them, average {np.round(found.mean(axis=0), 1)}, give or take {np.round(found.std(axis=0), 1)}")
    good = True
    print("They stand out of the bed by, and without their thump:")
    for path in sorted(glob.glob(os.path.join(saved, "Ambience", "S_*Bed.wav"))):
        rate, bed = wavfile.read(path)
        under = np.array([db(np.percentile(loudness(bed / 32768.0, rate, hz), 95)) for hz in OCTAVES])
        margins = {name: np.stack([(found - under).max(axis=1), (found - under)[:, 1:].max(axis=1)], axis=1) for name, found in kinds.items()}
        recorded, faintest, tenth = margins["recorded"].min(axis=0), margins["made"].min(axis=0), np.percentile(margins["made"], 10, axis=0)
        enough = np.all(faintest >= (MARGIN, MARGIN_ABOVE_THUMP)) and np.all(tenth >= recorded - 0.5)
        good &= bool(enough)
        say = lambda both: f"{both[0]:.1f} ({both[1]:.1f})"
        print(f"  {os.path.basename(path)[2:-7]:9} the faintest recorded {say(recorded)}, 1 in 10 made is under {say(tenth)}, the faintest {say(faintest)}{'' if enough else '  TOO LITTLE'}")
    if not good:
        raise SystemExit("Some are too hard to hear")


if __name__ == "__main__":
    main()
