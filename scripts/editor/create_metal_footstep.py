"""Makes /Game/SweepSnipe/Audio/MS_FootstepMetal, a MetaSound: a boot coming down on steel, made anew for every step. Run it with
scripts/create-metasounds.ps1. footstep_tools.py says how steps are made, and what they have to keep to.

Less grit than on stone, and the plate rings a little: three notes that don't belong together, each somewhere else every time.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from footstep_tools import make_footstep  # noqa: E402

make_footstep("MS_FootstepMetal", level=0.54, thump=1.18, lasts=0.04,
              bands=((150.0, 400.0, -12.8, 0.016), (400.0, 1200.0, -20.0, 0.012), (1200.0, 5000.0, -24.4, 0.012)),
              tones=((470.0, 640.0, 0.07, 0.03), (1500.0, 1950.0, 0.032, 0.036), (2950.0, 3700.0, 0.016, 0.026)))
