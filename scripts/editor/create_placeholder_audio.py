"""Creates placeholder combat sounds in /Game/SweepSnipe/Audio, synthesized here so no outside audio is used.

Each cue is a short mono WAV generated with plain Python (written under Saved/PlaceholderAudio), imported as a
SoundWave, and given an attenuation asset: SA_Report (heard across the range) for the rifle report, SA_Impact for
everything that happens at a point in the world. Owner-only cues (cycle, zoom, reload, shield warning, recharge)
are played 2D by the game, so their attenuation is ignored. Rerunning replaces the assets.
Arguments, if any, are the names of the only sounds to import (S_GrenadeThrow ...).

These are stand-ins with the right timing and character; swap in real sounds by replacing the assets or by
pointing the Audio settings (USweepSnipeSettings) at other sounds.
"""
import math
import os
import random
import struct
import sys
import wave

import unreal

PACKAGE = "/Game/SweepSnipe/Audio"
RATE = 44100
OUT_DIR = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "PlaceholderAudio")

random.seed(7)


def silence(seconds):
    return [0.0] * int(seconds * RATE)


def mix(*tracks):
    length = max(len(t) for t in tracks)
    out = [0.0] * length
    for track in tracks:
        for i, value in enumerate(track):
            out[i] += value
    return out


def offset(track, seconds):
    return silence(seconds) + track


def noise(seconds, decay, cutoff=1.0, gain=1.0):
    """White noise with an exponential decay (time constant in seconds) through a one-pole low-pass (0..1)."""
    out, low = [], 0.0
    for i in range(int(seconds * RATE)):
        t = i / RATE
        low += cutoff * (random.uniform(-1.0, 1.0) - low)
        out.append(low * gain * math.exp(-t / decay))
    return out


def high_pass(track, amount=0.95):
    out, prev_in, prev_out = [], 0.0, 0.0
    for value in track:
        prev_out = amount * (prev_out + value - prev_in)
        prev_in = value
        out.append(prev_out)
    return out


def tone(seconds, start_hz, end_hz, decay, gain=1.0, square=False, attack=0.002):
    """A sine (or soft square) sweeping from start_hz to end_hz."""
    out, phase = [], 0.0
    count = int(seconds * RATE)
    for i in range(count):
        t = i / RATE
        hz = start_hz + (end_hz - start_hz) * (i / max(count - 1, 1))
        phase += 2.0 * math.pi * hz / RATE
        value = math.sin(phase)
        if square:
            value = math.tanh(4.0 * value)
        envelope = min(1.0, t / attack) * math.exp(-t / decay)
        out.append(value * gain * envelope)
    return out


def click(gain=0.6):
    return high_pass(noise(0.012, 0.003, cutoff=0.9, gain=gain), 0.9)


def low_pass(track, hz, passes=3):
    """A steep low-pass at hz: a second-order Butterworth filter run several times."""
    k = math.tan(math.pi * hz / RATE)
    norm = 1.0 / (1.0 + math.sqrt(2.0) * k + k * k)
    b0, a1, a2 = k * k * norm, 2.0 * (k * k - 1.0) * norm, (1.0 - math.sqrt(2.0) * k + k * k) * norm
    for _ in range(passes):
        out, x1, x2, y1, y2 = [], 0.0, 0.0, 0.0, 0.0
        for x in track:
            y = b0 * (x + 2.0 * x1 + x2) - a1 * y1 - a2 * y2
            x1, x2, y1, y2 = x, x1, y, y1
            out.append(y)
        track = out
    return track


def ring(track, modes, tail=0.12):
    """Runs a track through ringing metal parts: a two-pole resonator per (hz, decay seconds, gain), summed."""
    source = track + silence(tail)
    out = [0.0] * len(source)
    for hz, decay, gain in modes:
        radius = math.exp(-1.0 / (decay * RATE))
        angle = 2.0 * math.pi * hz / RATE
        a1, a2, scale = 2.0 * radius * math.cos(angle), -radius * radius, gain * math.sin(angle)
        y1 = y2 = 0.0
        for i, value in enumerate(source):
            y1, y2 = value * scale + a1 * y1 + a2 * y2, y1
            out[i] += y1
    return out


# The scope's zoom motor under load: gear noise ringing the housing, as (hz, decay seconds, gain). The long-ringing
# mode near 2.7 kHz is the whine that carries it; the short ones only shape the hiss around it. Nothing down low: it's
# a small motor, not a bolt.
SCOPE_DRIVE = [
    (2680, 0.0100, 0.27), (2920, 0.0040, 0.24), (3950, 0.0030, 0.30), (1350, 0.0016, 0.26), (1900, 0.0010, 0.30),
    (3300, 0.0010, 0.36), (5400, 0.0006, 0.55), (7600, 0.0006, 0.65), (9900, 0.0012, 0.60),
]


def scope_sound(zoom_in):
    """The scope's zoom motor: a fine, grainy servo whir that spins up under load, then coasts on a thin clean whine.
    In is one push that ends on a small tick as the lens reaches its stop, and coasts out. Out is longer: it pulls
    back, coasts for a moment, and pulls again to settle.
    """
    # Its own random stream, so changing this doesn't change the other sounds.
    rng = random.Random(11 if zoom_in else 12)

    def drive(seconds, attack, release):
        """The motor under load. The gears catch unevenly, so the level jumps from one few-millisecond grain to the next."""
        count = int(seconds * RATE)
        source, level, target, left = [], 0.5, 0.5, 0
        for i in range(count):
            if left == 0:
                target, left = rng.uniform(0.2, 1.0), int(rng.uniform(0.003, 0.012) * RATE)
            left -= 1
            level += 0.01 * (target - level)
            t = i / RATE
            source.append(rng.uniform(-1.0, 1.0) * level * min(1.0, t / attack, (seconds - t) / release))
        out = high_pass(high_pass(ring(source, SCOPE_DRIVE, tail=0.03), 0.88), 0.88)
        rms = math.sqrt(sum(v * v for v in out[:count]) / count)
        return [v / rms for v in out]

    def coast(seconds, attack, release, gain):
        """The motor spinning free: a whine and its overtones, creeping up in pitch as the load comes off."""
        out, phase = [], 0.0
        for i in range(int(seconds * RATE)):
            t = i / RATE
            phase += 2.0 * math.pi * (1655 - 75 * math.exp(-t / 0.018)) / RATE
            value = sum(g * math.sin(n * phase) for n, g in ((1, 0.3), (2, 0.7), (3, 0.55), (4, 0.65), (5, 0.3), (6, 0.5)))
            value += rng.uniform(-0.5, 0.5)
            out.append(value * gain * min(1.0, t / attack) * min(1.0, (seconds - t) / release))
        return out

    if zoom_in:
        tick = ring([rng.uniform(-1.0, 1.0) for _ in range(int(0.004 * RATE))], [(2690, 0.005, 0.5), (3900, 0.002, 0.5), (1400, 0.002, 0.4)], tail=0.03)
        top = max(abs(v) for v in tick)
        return mix(drive(0.168, 0.035, 0.012), offset([v * 3.6 / top for v in tick], 0.150), offset(coast(0.085, 0.012, 0.070, 0.24), 0.155))
    return mix(
        drive(0.220, 0.070, 0.022),
        offset(coast(0.095, 0.015, 0.035, 0.42), 0.200),
        offset([v * 0.85 for v in drive(0.110, 0.030, 0.025)], 0.262),
    )


def normalize(track, peak=0.9):
    top = max(abs(v) for v in track) or 1.0
    return [v * peak / top for v in track]


# Peak levels for sounds that shouldn't be as loud as the rest: the scope is used constantly and is right at the ear.
PEAKS = {"S_ZoomIn": 0.4, "S_ZoomOut": 0.4}


def write_wav(name, track):
    os.makedirs(OUT_DIR, exist_ok=True)
    path = os.path.join(OUT_DIR, f"{name}.wav")
    data = normalize(track, PEAKS.get(name, 0.9))
    with wave.open(path, "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(b"".join(struct.pack("<h", int(max(-1.0, min(1.0, v)) * 32767)) for v in data))
    return path


def make_sounds():
    sounds = {}
    # Rifle report: a sharp crack, a low thump and a long rolling tail.
    sounds["S_RifleReport"] = mix(
        high_pass(noise(0.08, 0.012, cutoff=1.0, gain=1.0), 0.8),
        tone(0.5, 90, 40, 0.12, gain=0.9),
        noise(1.8, 0.45, cutoff=0.08, gain=0.6),
    )
    # Bolt cycling between shots: back, then forward.
    sounds["S_RifleCycle"] = mix(click(0.7), offset(click(0.9), 0.16), offset(tone(0.05, 300, 200, 0.02, 0.2), 0.16))
    sounds["S_ZoomIn"] = low_pass(scope_sound(zoom_in=True), 11000)
    sounds["S_ZoomOut"] = low_pass(scope_sound(zoom_in=False), 11000)
    # Reload: magazine out, magazine in, bolt. Spread over the placeholder 2.5 s reload.
    sounds["S_RifleReload"] = mix(offset(click(0.6), 0.2), offset(click(0.8), 1.3), offset(click(0.7), 2.1), offset(click(0.9), 2.25))
    # Near miss: a sharp supersonic crack with a short whiz.
    sounds["S_NearMiss"] = mix(high_pass(noise(0.02, 0.004, gain=1.0), 0.7), high_pass(noise(0.15, 0.05, cutoff=0.6, gain=0.4), 0.9))
    sounds["S_WorldImpact"] = mix(noise(0.12, 0.03, cutoff=0.3, gain=1.0), click(0.5))
    # Ricochet: an impact, then a falling whine.
    sounds["S_Ricochet"] = mix(click(0.7), tone(0.45, 3200, 1400, 0.18, gain=0.5))
    # Shield hit: an electric zap. Shield break: a crackling pop and a falling tone.
    sounds["S_ShieldHit"] = mix(tone(0.15, 520, 380, 0.06, gain=0.7, square=True), noise(0.15, 0.04, cutoff=0.7, gain=0.4))
    crackle = mix(*[offset(click(random.uniform(0.3, 0.8)), random.uniform(0.0, 0.35)) for _ in range(14)])
    sounds["S_ShieldBreak"] = mix(tone(0.4, 700, 150, 0.15, gain=0.8, square=True), crackle, noise(0.3, 0.08, cutoff=0.5, gain=0.5))
    # Body hit: a dull thud. Headshot: a harder crack on top of the thud.
    sounds["S_BodyHit"] = mix(tone(0.15, 140, 80, 0.05, gain=1.0), noise(0.1, 0.02, cutoff=0.2, gain=0.6))
    sounds["S_Headshot"] = mix(sounds["S_BodyHit"], high_pass(noise(0.05, 0.01, gain=0.8), 0.85), offset(tone(0.12, 1400, 1300, 0.05, 0.3), 0.01))
    # Victim cues: the low-shield beep and the rising recharge.
    sounds["S_LowShieldBeep"] = tone(0.09, 880, 880, 0.2, gain=0.6, square=True)
    sounds["S_ShieldRecharge"] = tone(1.0, 300, 1200, 0.6, gain=0.5, attack=0.25)
    # Grenade: a whoosh as it's thrown, a hard clink off the world, and a wet slap with a rising chirp when it sticks.
    sounds["S_GrenadeThrow"] = high_pass([v * math.sin(math.pi * i / (0.28 * RATE)) for i, v in enumerate(noise(0.28, 1.0, cutoff=0.25))], 0.97)
    sounds["S_GrenadeBounce"] = mix(click(0.6), tone(0.12, 1900, 1750, 0.03, gain=0.6), tone(0.1, 420, 380, 0.03, gain=0.5))
    sounds["S_GrenadeStick"] = mix(noise(0.08, 0.02, cutoff=0.4, gain=1.0), offset(tone(0.18, 600, 2000, 0.1, gain=0.6, square=True), 0.03))
    # Fuse: a sizzle under beeps that speed up over the 3 s fuse.
    fuse = [v * 0.15 for v in high_pass(noise(3.0, 30.0, cutoff=0.8), 0.9)]
    at, gap = 0.0, 0.4
    while at < 2.95:
        fuse = mix(fuse, offset(tone(0.05, 1300 + 250 * at, 1300 + 250 * at, 0.03, gain=0.6), at))
        at, gap = at + gap, max(0.06, gap * 0.85)
    sounds["S_GrenadeFuse"] = fuse[:int(3.0 * RATE)]
    # Explosion: a crack, a deep falling thump and a rumbling tail.
    sounds["S_GrenadeExplosion"] = mix(high_pass(noise(0.1, 0.02), 0.8), tone(0.9, 110, 28, 0.3, gain=1.2), noise(2.0, 0.4, cutoff=0.06, gain=1.5))
    # Pickup: a clip snapping shut and a short rising chirp.
    sounds["S_GrenadePickup"] = mix(click(0.8), offset(click(0.6), 0.06), offset(tone(0.12, 500, 900, 0.06, gain=0.4), 0.05))
    return sounds


def make_attenuation(name, inner_radius, falloff_distance):
    path = f"{PACKAGE}/{name}"
    # Update in place when it exists: the sounds reference it, so it can't simply be deleted and recreated.
    asset = unreal.load_asset(f"{path}.{name}")
    if asset is None:
        asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, PACKAGE, unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
    settings = asset.get_editor_property("attenuation")
    settings.set_editor_property("attenuate", True)
    settings.set_editor_property("spatialize", True)
    settings.set_editor_property("falloff_distance", falloff_distance)
    settings.set_editor_property("attenuation_shape_extents", unreal.Vector(inner_radius, 0.0, 0.0))
    asset.set_editor_property("attenuation", settings)
    unreal.EditorAssetLibrary.save_asset(path)
    return asset


M = 100.0
report_attenuation = make_attenuation("SA_Report", 30 * M, 500 * M)
impact_attenuation = make_attenuation("SA_Impact", 3 * M, 60 * M)

tasks = []
for name, track in make_sounds().items():
    if len(sys.argv) > 1 and name not in sys.argv[1:]:
        continue
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", write_wav(name, track))
    task.set_editor_property("destination_path", PACKAGE)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    tasks.append(task)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

created = []
for task in tasks:
    name = os.path.splitext(os.path.basename(task.get_editor_property("filename")))[0]
    path = f"{PACKAGE}/{name}"
    # Right after a reimport the new object may not be found by path yet; the task knows what it made.
    imported = [obj for obj in task.get_editor_property("imported_object_paths")]
    sound = unreal.load_asset(imported[0]) if imported else unreal.load_asset(f"{path}.{name}")
    if sound is None:
        unreal.log_warning(f"Couldn't load {path} after import")
        continue
    sound.set_editor_property("attenuation_settings", report_attenuation if name in ("S_RifleReport", "S_GrenadeExplosion") else impact_attenuation)
    # Short effects: keep the whole sound in memory instead of streaming it in on first play, uncompressed so the
    # first play has nothing to decode. They're small enough for that to cost little memory.
    sound.set_editor_property("loading_behavior", unreal.SoundWaveLoadingBehavior.FORCE_INLINE)
    sound.set_editor_property("sound_asset_compression_type", unreal.SoundAssetCompressionType.PCM)
    unreal.EditorAssetLibrary.save_asset(path)
    created.append(name)

RESULT = f"{len(created)} sounds in {PACKAGE}: {', '.join(created)}"
RESULT
