"""Makes /Game/SweepSnipe/Audio/MS_ImpactEarth, a MetaSound: a bullet hitting soil or grass, different each time. Run it with
scripts/create-metasounds.ps1.

It plays one of the recordings of stone with only its weight left, a soft thump under it, and soil that patters down after.
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from metasound_tools import BAND_PASS, FILTER, LOW_PASS, NOISE, SINE, WHITE, MetaSound  # noqa: E402

PACKAGE = "/Game/SweepSnipe/Audio"
LEVEL = 1.5

hit = MetaSound("MS_ImpactEarth")
sides, done = hit.recorded([f"{PACKAGE}/S_WorldImpact{index}" for index in range(1, 5)], pitch=1.5)
dull = hit.node(FILTER, In=sides[0], Cutoff_Frequency=hit.between(650.0, 1000.0), Type=LOW_PASS)
thump = hit.times(hit.times(hit.node(SINE, Frequency=hit.between(85.0, 130.0)), hit.fade(0.002, 0.018, 0.03)[0]), hit.between(0.14, 0.25))
soil = hit.node(FILTER, In=hit.node(NOISE, Type=WHITE), Cutoff_Frequency=hit.between(700.0, 1700.0), Bandwidth=1.5, Type=BAND_PASS)
soil = hit.times(hit.times(soil, hit.fade(0.008, 0.025, 0.055)[0]), hit.between(0.05, 0.16))
hit.save(PACKAGE, hit.capped(hit.times(hit.plus(dull, thump, soil), LEVEL)), done, like=unreal.load_asset(f"{PACKAGE}/S_WorldImpact1"))

unreal.log("METASOUND READY: MS_ImpactEarth")
