# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "scipy", "soundfile"]
# ///
"""Cuts monody's render of the sound effects into one file each, for scripts/editor/import_effects.py.

    uv run --script scripts/audio/cut_effects.py <render.wav> <folder> [S_Headshot ...]

The effects are made in monody (a DAW), at 60 bpm, so a beat is a second, one after another in one project, after the raw
recordings (make_effect_candidates.py). Each is made about as loud as the first placeholder it replaces, where that's found in
src/SweepSnipe/Saved/PlaceholderAudio. Writes <folder>/<sound>_<version>.wav: 48 kHz, mono.
"""
import os
import sys

import numpy as np
import soundfile

from mix_effects import OLD, PEAK, RATE, loudness

# By sound: where each version starts in the render, in seconds, and the most it may last.
SOUNDS = {
    "S_ShieldBreak": ((20, 24), 1.6),
    "S_Headshot": ((28, 32), 0.6),
    "S_RifleReload": ((36, 40), 2.5),
    "S_ShieldHit": ((46, 48, 170, 172, 174), 0.6),
    "S_BodyHit": ((50, 52), 0.6),
    "S_ShieldRecharge": ((54, 57), 2.0),
    "S_LowShieldBeep": ((60, 62), 0.4),
    "S_RifleCycle": ((64, 66, 176, 178, 180), 0.5),
    "S_GrenadeThrow": ((70, 72), 0.6),
    "S_GrenadeBounce": ((74, 76), 0.6),
    "S_GrenadeStick": ((78, 80), 0.6),
    "S_GrenadeFuse": ((82, 87), 3.0),  # GrenadeFuseSeconds.
    "S_GrenadeExplosion": ((92, 97), 2.6),
    "S_GrenadePickup": ((102, 104), 0.6),
    "S_WorldImpact": ((108, 110, 164, 166, 168), 0.6),
    "S_Ricochet": ((112, 115), 1.6),
    "S_NearMiss": ((118, 120), 0.6),
    "S_MeleeSwing": ((126, 128), 0.5),
    "S_MeleeHit": ((130, 132), 0.5),
    "S_RifleDryFire": ((134, 136), 0.3),
    "S_WeaponSwitch": ((138, 141), 0.8),
    "S_LauncherPickup": ((145, 147), 0.6),
    "S_LobbyJoin": ((149, 152), 1.4),
    "S_LobbyReady": ((155, 158), 1.6),
}
# Made as loud as another sound than their own placeholder, give or take some dB. The grenade's was nearly all bass, so it says
# little, and the rocket's explosion has to stay the bigger one.
LOUD_AS = {"S_GrenadeExplosion": ("S_RocketExplosion", -3.0)}


def main():
    render, rate = soundfile.read(sys.argv[1], always_2d=True)
    assert rate == RATE
    render = render.mean(axis=1)
    folder = sys.argv[2]
    # With names, only those sounds.
    chosen = sys.argv[3:] or SOUNDS
    os.makedirs(folder, exist_ok=True)
    for name in chosen:
        starts, longest = SOUNDS[name]
        model, db = LOUD_AS.get(name, (name, 0.0))
        old = os.path.join(OLD, f"{model}.wav")
        target = loudness(*soundfile.read(old)) * 10 ** (db / 20) if os.path.exists(old) else None
        for version, start in enumerate(starts, 1):
            # Their first hits begin 2 ms early.
            first = int((start - 0.002) * RATE)
            sound = render[first:first + int(longest * RATE)].copy()
            # To where it has died away.
            sound = sound[:np.flatnonzero(np.abs(sound) > 10 ** (-60 / 20) * np.abs(sound).max())[-1] + 1]
            fade = min(len(sound) // 4, int(0.03 * RATE))
            sound[-fade:] *= np.linspace(1, 0, fade)
            sound *= PEAK / np.abs(sound).max()
            if target:
                sound *= min(target / loudness(sound), 10 ** (6 / 20))
            over = np.abs(sound) > 0.6
            sound[over] = np.sign(sound[over]) * (0.6 + (PEAK - 0.6) * np.tanh((np.abs(sound[over]) - 0.6) / (PEAK - 0.6)))
            soundfile.write(os.path.join(folder, f"{name}_{version}.wav"), sound, RATE, subtype="PCM_16")
            against = f", {20 * np.log10(loudness(sound) / target):+.1f} dB against the target" if target else ""
            print(f"{name}_{version}: {len(sound) / RATE:.2f} s, peak {np.abs(sound).max():.2f}{against}")


if __name__ == "__main__":
    main()
