# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "scipy", "soundfile"]
# ///
"""The shots, and what else a bullet makes heard, as the game varies them while playing, against the recordings they're made from.

    uv run --script scripts/audio/check_shots.py

Run the test SweepSnipe.Audio.VariedShots first: it leaves some in Saved/Shots. A shot must still sound like the same rifle, so it
mustn't be much louder or duller in any octave, and it mustn't hide footsteps for longer: a step FAR_STEP metres off has to be MARGIN
dB clear of it in some octave as soon as it was of the recordings.
"""
import glob
import os

import numpy as np
import soundfile

from make_ambience import FAR_STEP, MARGIN, OCTAVES, STEP_GAIN, db, loudness

SAVED = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "src", "SweepSnipe", "Saved")
# How much louder or quieter an octave may be than any of the recordings is, and how much longer a step may be hidden, in seconds.
MOST_DB = {"Shot": 3.0, "Bolt": 3.0, "Ricochet": 6.0, "Impact": 6.0, "NearMiss": 6.0}
# Other surfaces are to sound unlike the recordings, which are of stone. They may have less of anything, but not much more.
OTHERS = {"MetalImpact": 12.0, "WoodImpact": 9.0, "EarthImpact": 9.0}
LONGER = 0.12


def over_time(path):
    """The level in each octave, for each 40 ms, both ears together."""
    sound, rate = soundfile.read(path)
    return np.array([db(loudness(sound, rate, hz)) for hz in OCTAVES])


def main():
    steps = np.array([[db(loudness(*soundfile.read(path), hz).max() * STEP_GAIN) for hz in OCTAVES]
                      for path in sorted(glob.glob(os.path.join(SAVED, "PlaceholderAudio", "S_Footstep*.wav")))])
    good = True
    for name, recordings in (("Shot", "PlaceholderAudio/S_RifleReport[1-4].wav"), ("Bolt", "EffectMonody/Picked/S_RifleCycle[1-4].wav"), ("Ricochet", "EffectMonody/Picked/S_Ricochet.wav"),
                             ("Impact", "EffectMonody/Picked/S_WorldImpact[1-4].wav"), ("NearMiss", "EffectMonody/Picked/S_NearMiss.wav"),
                             *((other, "EffectMonody/Picked/S_WorldImpact[1-4].wav") for other in OTHERS)):
        before = [over_time(path) for path in sorted(glob.glob(os.path.join(SAVED, recordings)))]
        after = [over_time(path) for path in sorted(glob.glob(os.path.join(SAVED, "Shots", f"{name}*.wav")))]
        if not before or not after or not len(steps):
            raise SystemExit(f"Something to compare {name} with is missing in {SAVED}")
        tops = {when: np.array([levels.max(axis=1) for levels in sounds]) for when, sounds in (("before", before), ("after", after))}
        low, high = (tops["after"].min(axis=0) - tops["before"].min(axis=0)), (tops["after"].max(axis=0) - tops["before"].max(axis=0))

        def hidden(levels):
            """Until when the average step isn't clear in any octave."""
            clear = (steps.mean(axis=0)[:, None] - levels >= MARGIN).any(axis=0)
            return 0.04 * (np.nonzero(~clear)[0][-1] + 1 if (~clear).any() else 0)

        longest = {when: max(map(hidden, sounds)) for when, sounds in (("before", before), ("after", after))}
        fits = (name in OTHERS or low.min() >= -MOST_DB[name]) and high.max() <= {**MOST_DB, **OTHERS}[name] and longest["after"] <= longest["before"] + LONGER
        good &= bool(fits)
        print(f"{name}: {len(after)} of them, octaves {OCTAVES}")
        print(f"  recorded  {np.round(tops['before'].mean(axis=0), 1)}, give or take {np.round(tops['before'].std(axis=0), 1)}")
        print(f"  varied    {np.round(tops['after'].mean(axis=0), 1)}, give or take {np.round(tops['after'].std(axis=0), 1)}")
        print(f"  the quietest against the quietest recorded {np.round(low, 1)}, the loudest against the loudest {np.round(high, 1)}")
        print(f"  hides a step {FAR_STEP:.0f} m off for {longest['after']:.2f} s, recorded {longest['before']:.2f} s{'' if fits else '  TOO DIFFERENT'}")
    if not good:
        raise SystemExit("They've strayed too far from the recordings")


if __name__ == "__main__":
    main()
