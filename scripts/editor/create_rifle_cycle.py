"""Makes /Game/SweepSnipe/Audio/MS_RifleCycle, a MetaSound: the rifle's bolt after a shot, a little different each time. Run it with
scripts/create-metasounds.ps1.

It plays one of the four recordings, S_RifleCycle1 to 4, and changes little, as it's one machine and the player hears their own after
every shot: the pitch by half a semitone, and how much weight and bite it has. Nothing is added to it.
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from metasound_tools import MetaSound  # noqa: E402

PACKAGE = "/Game/SweepSnipe/Audio"
LEVEL = 1.0

bolt = MetaSound("MS_RifleCycle")
sides, done = bolt.recorded([f"{PACKAGE}/S_RifleCycle{index}" for index in range(1, 5)], pitch=0.5)
sides = bolt.tilted(sides, low_hz=400.0, low=(-0.25, 0.25), high_hz=3000.0, high=(-0.15, 0.3))
bolt.save(PACKAGE, bolt.capped(bolt.times(sides[0], LEVEL)), done, like=unreal.load_asset(f"{PACKAGE}/S_RifleCycle1"))

unreal.log("METASOUND READY: MS_RifleCycle")
