"""Makes /Game/SweepSnipe/Audio/MS_Footstep, a MetaSound: a boot coming down on stone or concrete, made anew for every step. Run it with
scripts/create-metasounds.ps1. footstep_tools.py says how steps are made, and what they have to keep to.

The level makes them as easy to hear as the six recorded ones were. The grit is a little louder than in those, as of so many steps the
faintest would be harder to hear.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from footstep_tools import make_footstep  # noqa: E402

make_footstep("MS_Footstep", level=0.54, thump=1.2, bands=((150.0, 400.0, -12.5, 0.016), (400.0, 1200.0, -19.0, 0.013), (1200.0, 5000.0, -26.5, 0.018)))
