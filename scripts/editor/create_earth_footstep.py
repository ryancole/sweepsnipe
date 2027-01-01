"""Makes /Game/SweepSnipe/Audio/MS_FootstepEarth, a MetaSound: a boot coming down on soil or grass, made anew for every step. Run it with
scripts/create-metasounds.ps1. footstep_tools.py says how steps are made, and what they have to keep to.

Softer, and it goes on for longer: soil that gives, and dry grass that rustles.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from footstep_tools import make_footstep  # noqa: E402

make_footstep("MS_FootstepEarth", level=0.54, thump=1.18, lasts=0.042,
              bands=((150.0, 400.0, -13.0, 0.018), (400.0, 1200.0, -22.0, 0.022), (1200.0, 5000.0, -30.3, 0.036)))
