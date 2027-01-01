"""Makes /Game/SweepSnipe/Audio/MS_ImpactWood, a MetaSound: a bullet hitting wood, different each time. Run it with
scripts/create-metasounds.ps1.

It plays one of the recordings of stone without its highs, with a hollow knock under it and the crack of splinters on top.
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from metasound_tools import BAND_PASS, FILTER, LOW_PASS, NOISE, SINE, WHITE, MetaSound  # noqa: E402

PACKAGE = "/Game/SweepSnipe/Audio"
LEVEL = 1.2

hit = MetaSound("MS_ImpactWood")
sides, done = hit.recorded([f"{PACKAGE}/S_WorldImpact{index}" for index in range(1, 5)], pitch=1.5)
dull = hit.node(FILTER, In=sides[0], Cutoff_Frequency=hit.between(1500.0, 2400.0), Type=LOW_PASS)
knock = hit.times(hit.times(hit.node(SINE, Frequency=hit.between(210.0, 340.0)), hit.fade(0.001, 0.016, 0.03)[0]), hit.between(0.25, 0.42))
crack = hit.node(FILTER, In=hit.node(NOISE, Type=WHITE), Cutoff_Frequency=hit.between(1300.0, 2600.0), Bandwidth=1.0, Type=BAND_PASS)
crack = hit.times(hit.times(crack, hit.fade(0.001, 0.006, 0.018)[0]), hit.between(0.1, 0.35))
hit.save(PACKAGE, hit.capped(hit.times(hit.plus(dull, knock, crack), LEVEL)), done, like=unreal.load_asset(f"{PACKAGE}/S_WorldImpact1"))

unreal.log("METASOUND READY: MS_ImpactWood")
