"""Makes /Game/SweepSnipe/Audio/MS_RifleReport, a MetaSound: the rifle's shot, a little different each time. Run it with
scripts/create-metasounds.ps1.

It plays one of the four recorded shots, S_RifleReport1 to 4, and varies what it can without making it another rifle: the pitch by a
third of a semitone, how much weight and how much bite it has, and a fresh crack on top, which is over in a few hundredths of a second.
The long tail is the recording's alone, as it hides footsteps: scripts/audio/check_shots.py checks that it hides them no longer.
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from metasound_tools import FILTER, HIGH_PASS, NOISE, WHITE, MetaSound  # noqa: E402

PACKAGE = "/Game/SweepSnipe/Audio"
LEVEL = 0.97  # As loud as the recorded ones, on average.

shot = MetaSound("MS_RifleReport", stereo=True)
sides, done = shot.recorded([f"{PACKAGE}/S_RifleReport{index}" for index in range(1, 5)], pitch=0.35, stereo=True)
sides = shot.tilted(sides, low_hz=180.0, low=(-0.25, 0.25), high_hz=3000.0, high=(-0.05, 0.5))  # Changing the pitch costs some highs.
crack = shot.times(shot.node(FILTER, In=shot.node(NOISE, Type=WHITE), Cutoff_Frequency=shot.between(1800.0, 3600.0), Type=HIGH_PASS), shot.fade(0.0002, 0.004, 0.010)[0])
crack = shot.times(crack, shot.between(0.05, 0.25))
shot.save(PACKAGE, [shot.capped(shot.times(shot.plus(side, crack), LEVEL)) for side in sides], done, like=unreal.load_asset(f"{PACKAGE}/S_RifleReport1"))

unreal.log("METASOUND READY: MS_RifleReport")
