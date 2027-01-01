"""Makes /Game/SweepSnipe/Audio/MS_Ricochet, a MetaSound: a bullet bouncing off something, different each time. Run it with
scripts/create-metasounds.ps1.

There's one recording, S_Ricochet, so this varies it more than the shot: the pitch by two semitones, its weight and bite, and a whine
over it that starts somewhere else each time, falls and flutters.
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from metasound_tools import SINE, MetaSound  # noqa: E402

PACKAGE = "/Game/SweepSnipe/Audio"
LEVEL = 0.95

bounce = MetaSound("MS_Ricochet")
sides, done = bounce.recorded([f"{PACKAGE}/S_Ricochet"], pitch=2.0)
sides = bounce.tilted(sides, low_hz=400.0, low=(-0.3, 0.3), high_hz=3000.0, high=(-0.2, 0.4))
fall = bounce.times(bounce.fade(0.0001, 0.08, 0.16)[0], bounce.between(700.0, 1900.0))
flutter = bounce.times(bounce.node(SINE, Frequency=bounce.between(18.0, 45.0)), bounce.between(20.0, 110.0))
whine = bounce.node(SINE, Frequency=bounce.between(1100.0, 2000.0), Modulation=bounce.plus(fall, flutter))
whine = bounce.times(bounce.times(whine, bounce.fade(0.012, 0.05, 0.11)[0]), bounce.between(0.03, 0.14))
bounce.save(PACKAGE, bounce.capped(bounce.times(bounce.plus(sides[0], whine), LEVEL)), done, like=unreal.load_asset(f"{PACKAGE}/S_Ricochet"))

unreal.log("METASOUND READY: MS_Ricochet")
