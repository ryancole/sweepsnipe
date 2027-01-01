"""Makes /Game/SweepSnipe/Audio/MS_Footstep, a MetaSound: a boot coming down, made anew for every step. Run it with
scripts/create-metasounds.ps1.

Each step is what footstep() in create_placeholder_audio.py makes: a thump that drops in pitch, and grit in three bands. There, six
were recorded, and everyone cycled through them. Here such numbers are drawn while playing, so that no two steps are the same. The grit is
a little louder than there and its loudness is drawn from half the range, as of so many steps the faintest would be harder to hear.
How loud a step is changes little, as steps must always be heard: the test SweepSnipe.Audio.Footsteps checks that, and leaves some in
Saved/Footsteps for scripts/audio/check_footsteps.py.
"""
import math
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from metasound_tools import BAND_PASS, ENVELOPE, FILTER, NOISE, RANDOM_TIME, SHAPER, SINE, TANH, WHITE, MetaSound, Output  # noqa: E402

PACKAGE = "/Game/SweepSnipe/Audio"
RATE = 48000.0
LEVEL = 0.54  # So that they are as easy to hear as the recorded ones were: check_footsteps.py compares them.

step = MetaSound("MS_Footstep")


def fade(attack, shortest, longest):
    """1 at its loudest, then falling away as exp(-t / decay), with a decay between these, in seconds. Returns the fade, and its end."""
    # A straight line to the fourth power is close to that, and really ends.
    line = step.node(ENVELOPE, Trigger=step.on_play, Attack_Time=attack, Decay_Time=step.node(RANDOM_TIME, Min=4.0 * shortest, Max=4.0 * longest))
    square = step.times(line, line)
    return step.times(square, square), Output(line.node, "On Done")


def grit(low_hz, high_hz, decibels, decay):
    """Noise limited to a band, this loud (RMS) give or take 1 dB. Short noise varies as much again by itself."""
    centre = math.sqrt(low_hz * high_hz)
    band = step.node(NOISE, Type=WHITE)
    for _ in range(2):
        band = step.node(FILTER, In=band, Cutoff_Frequency=centre, Bandwidth=math.log2(high_hz / low_hz), Type=BAND_PASS)
    left = math.sqrt(1.0 / 3.0) * math.sqrt(math.pi / 4.0 * (high_hz - low_hz) / (RATE / 2.0))  # Of the noise, after both filters.
    gain = step.between(*(10.0 ** ((decibels + off) / 20.0) / left for off in (-1.0, 1.0)))
    return step.times(step.times(band, gain), fade(0.002, decay, decay)[0])


drop = step.times(fade(0.0001, 0.012, 0.012)[0], step.between(40.0, 65.0))
thump, done = fade(0.002, 0.020, 0.027)
body = step.times(step.times(step.node(SINE, Frequency=step.between(58.0, 72.0), Modulation=drop), thump), 1.2)
mixed = step.plus(body, grit(150.0, 400.0, -12.5, 0.016), grit(400.0, 1200.0, -19.0, 0.013), grit(1200.0, 5000.0, -26.5, 0.018))
asset = step.save(PACKAGE, step.node(SHAPER, In=mixed, Amount=1.3, OutputGain=LEVEL, Type=TANH), done, like=unreal.load_asset(f"{PACKAGE}/S_Footstep1"))
if asset.get_editor_property("attenuation_settings") != unreal.load_asset(f"{PACKAGE}/SA_Footstep"):
    raise RuntimeError("It doesn't fade as footsteps do")

unreal.log(f"METASOUND READY: {asset.get_path_name()}")
