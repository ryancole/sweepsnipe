"""Makes /Game/SweepSnipe/Audio/MS_WorldImpact, a MetaSound: a bullet hitting the ground or a wall, different each time. Run it with
scripts/create-metasounds.ps1.

It plays one of the four recordings, S_WorldImpact1 to 4, up to one and a half semitones higher or lower and with more or less weight and
bite, and lets a little grit fall after it: for how long, and how coarse, changes.
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from metasound_tools import BAND_PASS, FILTER, NOISE, WHITE, MetaSound  # noqa: E402

PACKAGE = "/Game/SweepSnipe/Audio"
LEVEL = 0.97

hit = MetaSound("MS_WorldImpact")
sides, done = hit.recorded([f"{PACKAGE}/S_WorldImpact{index}" for index in range(1, 5)], pitch=1.5)
sides = hit.tilted(sides, low_hz=300.0, low=(-0.3, 0.3), high_hz=3000.0, high=(-0.2, 0.5))
grit = hit.node(FILTER, In=hit.node(NOISE, Type=WHITE), Cutoff_Frequency=hit.between(1500.0, 4500.0), Bandwidth=1.5, Type=BAND_PASS)
grit = hit.times(hit.times(grit, hit.fade(0.004, 0.015, 0.05)[0]), hit.between(0.02, 0.16))
hit.save(PACKAGE, hit.capped(hit.times(hit.plus(sides[0], grit), LEVEL)), done, like=unreal.load_asset(f"{PACKAGE}/S_WorldImpact1"))

unreal.log("METASOUND READY: MS_WorldImpact")
