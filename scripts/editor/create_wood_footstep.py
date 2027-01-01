"""Makes /Game/SweepSnipe/Audio/MS_FootstepWood, a MetaSound: a boot coming down on boards, made anew for every step. Run it with
scripts/create-metasounds.ps1. footstep_tools.py says how steps are made, and what they have to keep to.

A hollow knock in place of some of the grit, and hardly any of its highs.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from footstep_tools import make_footstep  # noqa: E402

make_footstep("MS_FootstepWood", level=0.54, thump=1.18,
              bands=((150.0, 400.0, -15.0, 0.016), (400.0, 1200.0, -17.0, 0.010), (1200.0, 5000.0, -21.3, 0.008)),
              tones=((215.0, 300.0, 0.17, 0.02), (520.0, 680.0, 0.04, 0.012)))
