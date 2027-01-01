"""Makes /Game/SweepSnipe/Audio/MS_ImpactMetal, a MetaSound: a bullet hitting steel, different each time. Run it with
scripts/create-metasounds.ps1.

It plays one of the recordings of stone with less weight, and the plate rings: three notes that don't belong together, each somewhere else
every time, the higher the shorter.
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from metasound_tools import SINE, MetaSound  # noqa: E402

PACKAGE = "/Game/SweepSnipe/Audio"
LEVEL = 0.85

hit = MetaSound("MS_ImpactMetal")
sides, done = hit.recorded([f"{PACKAGE}/S_WorldImpact{index}" for index in range(1, 5)], pitch=1.5)
sides = hit.tilted(sides, low_hz=400.0, low=(-0.7, -0.4), high_hz=3000.0, high=(0.0, 0.5))
notes = [hit.times(hit.times(hit.node(SINE, Frequency=hit.between(low, high)), hit.fade(0.001, shortest, longest)[0]), hit.between(0.5 * level, level))
         for low, high, shortest, longest, level in ((950.0, 1500.0, 0.04, 0.065, 0.32), (2300.0, 3300.0, 0.03, 0.055, 0.28), (4300.0, 6200.0, 0.015, 0.03, 0.16))]
hit.save(PACKAGE, hit.capped(hit.times(hit.plus(sides[0], *notes), LEVEL)), done, like=unreal.load_asset(f"{PACKAGE}/S_WorldImpact1"))

unreal.log("METASOUND READY: MS_ImpactMetal")
