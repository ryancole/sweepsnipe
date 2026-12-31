"""Three sandstone boulders, 1.8 to 4.6 m long, and the texture of the rock, which maps use too. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/sandstone_boulders.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import os
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import OUT, write
from rock_parts import boulder


def make_textures():
    """Sand laid down in thin beds along u, some of them slanting, 3 m across. Mask: R tone, G dark crust in spots, B roughness."""
    rng = np.random.default_rng(57)
    size = 2048
    broad, fine, grain = noise(rng, size, 1.7, 2), noise(rng, size, 1.15, 8), noise(rng, size, 0.3, 120)
    v, u = np.mgrid[0:size, 0:size] / size

    def layers(count, slant, wave):
        """Lines of random strength, count of them from bottom to top."""
        strength = rng.random(count)
        at = (v + slant * u + wave * (broad - 0.5)) * count
        k, t = np.floor(at).astype(int), at % 1
        return strength[k % count] * (1 - step(0.7, 1, t)) + strength[(k + 1) % count] * step(0.7, 1, t)

    level, slanting = 0.6 * layers(46, 0, 0.05) + 0.4 * layers(150, 0, 0.05), layers(90, 1, 0.06)
    cross = step(0.52, 0.6, noise(rng, size, 1.9, 2))
    bands = level * (1 - cross) + slanting * cross
    pits = step(0.70, 0.84, noise(rng, size, 0.9, 30)) * step(0.45, 0.6, noise(rng, size, 1.6, 3))
    crack = step(0.988, 0.9985, 1 - np.abs(2 * noise(rng, size, 1.75, 4) - 1)) * step(0.48, 0.62, noise(rng, size, 1.6, 3))
    crust = step(0.6, 0.72, 0.65 * noise(rng, size, 1.3, 6) + 0.35 * noise(rng, size, 0.7, 40)) * step(0.45, 0.6, noise(rng, size, 1.7, 2))
    mask = np.stack([-0.13 + 0.34 * broad + 0.24 * fine + 0.46 * bands + 0.18 * grain - 0.35 * crack - 0.2 * pits, crust, 0.55 + 0.2 * fine + 0.2 * grain], -1)
    bumps = normal_map(0.24 * fine + 0.24 * bands + 0.05 * grain - 0.35 * crack - 0.26 * pits, 5.6)
    os.makedirs(OUT, exist_ok=True)
    save(OUT, "T_Prop_Sandstone_Mask", mask)
    save(OUT, "T_Prop_Sandstone_Normal", bumps)


def sandstone(name, seed, size):
    module(name)
    plain, shown = boulder(seed, size, (3, 0), (3, 0))
    collide(*plain)
    emit(*shown, "Sandstone")
    write(name)


make_textures()
sandstone("SandstoneA", 1, (1.5, 1.2, 1.15))
sandstone("SandstoneB", 2, (2.3, 1.7, 1.7))
sandstone("SandstoneC", 3, (0.9, 1.0, 0.75))
