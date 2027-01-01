"""Makes the footsteps, one MetaSound for each surface: see create_footstep.py and the others, which use it.

Each step is what footstep() in create_placeholder_audio.py makes: a thump that drops in pitch, and grit in bands of noise. There, six
were recorded, and everyone cycled through them. Here such numbers are drawn while playing, so that no two steps are the same. How loud a
step is changes little, and it's no easier or harder to hear on one surface than on another, as steps give players away: the test
SweepSnipe.Audio.Footsteps checks the first, and leaves some in Saved/Footsteps for scripts/audio/check_footsteps.py to check the rest.
"""
import math

import unreal

from metasound_tools import BAND_PASS, FILTER, NOISE, SHAPER, SINE, TANH, WHITE, MetaSound

PACKAGE = "/Game/SweepSnipe/Audio"
RATE = 48000.0


def make_footstep(name, level, thump, bands, tones=(), lasts=None):
    """thump: how strong it is. bands: of grit, as (lowest Hz, highest Hz, dB, decay). tones: what rings or knocks, as (lowest Hz,
    highest Hz, strength, decay). lasts: the decay that it takes to be over, if that's longer than the thump's."""
    step = MetaSound(name)

    def grit(low_hz, high_hz, decibels, decay):
        """Noise limited to a band, this loud (RMS) give or take 1 dB. Short noise varies as much again by itself."""
        centre = math.sqrt(low_hz * high_hz)
        band = step.node(NOISE, Type=WHITE)
        for _ in range(2):
            band = step.node(FILTER, In=band, Cutoff_Frequency=centre, Bandwidth=math.log2(high_hz / low_hz), Type=BAND_PASS)
        left = math.sqrt(1.0 / 3.0) * math.sqrt(math.pi / 4.0 * (high_hz - low_hz) / (RATE / 2.0))  # Of the noise, after both filters.
        gain = step.between(*(10.0 ** ((decibels + off) / 20.0) / left for off in (-1.0, 1.0)))
        return step.times(step.times(band, gain), step.fade(0.002, decay, decay)[0])

    def tone(low_hz, high_hz, strength, decay):
        made = step.times(step.node(SINE, Frequency=step.between(low_hz, high_hz)), step.fade(0.0015, decay, decay)[0])
        return step.times(made, step.between(0.85 * strength, 1.15 * strength))

    drop = step.times(step.fade(0.0001, 0.012, 0.012)[0], step.between(40.0, 65.0))
    fall, done = step.fade(0.002, 0.020, 0.027)
    if lasts:
        done = step.fade(0.0001, lasts, lasts)[1]
    body = step.times(step.times(step.node(SINE, Frequency=step.between(58.0, 72.0), Modulation=drop), fall), thump)
    mixed = step.plus(body, *(grit(*band) for band in bands), *(tone(*each) for each in tones))
    asset = step.save(PACKAGE, step.node(SHAPER, In=mixed, Amount=1.3, OutputGain=level, Type=TANH), done, like=unreal.load_asset(f"{PACKAGE}/S_Footstep1"))
    if asset.get_editor_property("attenuation_settings") != unreal.load_asset(f"{PACKAGE}/SA_Footstep"):
        raise RuntimeError("It doesn't fade as footsteps do")
    unreal.log(f"METASOUND READY: {asset.get_path_name()}")
