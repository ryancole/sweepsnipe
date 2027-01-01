"""Makes /Game/SweepSnipe/Audio/MS_NearMiss, a MetaSound: the crack of a bullet passing close, different each time. Run it with
scripts/create-metasounds.ps1.

There's one recording, S_NearMiss, so this varies it more than most: the pitch by two semitones, its weight and bite, and the air that
rushes in behind the bullet.
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from metasound_tools import BAND_PASS, FILTER, NOISE, WHITE, MetaSound  # noqa: E402

PACKAGE = "/Game/SweepSnipe/Audio"
LEVEL = 0.97

miss = MetaSound("MS_NearMiss")
sides, done = miss.recorded([f"{PACKAGE}/S_NearMiss"], pitch=2.0)
sides = miss.tilted(sides, low_hz=500.0, low=(-0.3, 0.3), high_hz=3000.0, high=(-0.2, 0.5))
air = miss.node(FILTER, In=miss.node(NOISE, Type=WHITE), Cutoff_Frequency=miss.between(900.0, 2600.0), Bandwidth=1.2, Type=BAND_PASS)
air = miss.times(miss.times(air, miss.fade(0.01, 0.03, 0.06)[0]), miss.between(0.04, 0.22))
miss.save(PACKAGE, miss.capped(miss.times(miss.plus(sides[0], air), LEVEL)), done, like=unreal.load_asset(f"{PACKAGE}/S_NearMiss"))

unreal.log("METASOUND READY: MS_NearMiss")
