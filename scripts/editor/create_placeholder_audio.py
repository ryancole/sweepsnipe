"""Creates placeholder combat sounds in /Game/SweepSnipe/Audio, synthesized here so no outside audio is used.

Each cue is a short WAV (mono, except the stereo rifle reports) generated with plain Python (written under Saved/PlaceholderAudio), imported as a
SoundWave, and given an attenuation asset: SA_Report (heard across the map, quieter and duller with distance) for shots and explosions, SA_Casing (heard
only close by) for a spent casing landing, SA_Footstep for footsteps, SA_Impact for
everything that happens at a point in the world. Owner-only cues (cycle, dry fire, zoom, shield warning, recharge)
are played 2D by the game, so their attenuation is ignored. A reload is 2D for its owner and carries as far as footsteps
for everyone else. Rerunning replaces the assets.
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


# How a rifle shot's loudness moves in each frequency band, in dB, at the times in SHOT_TIMES. The blast stays near full
# level for half a second, losing its top first, then rolls away as a low-mid rumble off the landscape.
SHOT_TIMES = (0.0, 0.05, 0.12, 0.24, 0.42, 0.65, 1.0, 1.5, 2.2, 3.2)
SHOT_BANDS = [
    # (low hz, high hz, levels, stereo width)
    (28, 60, (-20, -14, -17, -17, -20, -21, -28, -36, -45, -60), 0.0),
    (60, 120, (-17, -15, -16, -16, -20, -22, -28, -34, -42, -57), 0.0),
    (120, 250, (-15, -16, -17, -17, -20, -21, -22, -28, -36, -50), 0.4),
    (250, 500, (-14, -16, -17, -17, -21, -22, -22, -28, -37, -53), 0.6),
    (500, 1000, (-13, -16, -19, -19, -21, -21, -23, -29, -38, -57), 0.7),
    (1000, 2000, (-13, -18, -21, -20, -23, -24, -29, -37, -49, -70), 0.8),
    (2000, 4000, (-12, -19, -22, -21, -24, -28, -35, -45, -60, -80), 0.8),
    (4000, 9000, (-12, -21, -25, -26, -33, -41, -50, -62, -80, -90), 0.8),
]
RIFLE_REPORTS = 4


def band_noise(rng, count, low_hz, high_hz):
    """Noise limited to a band, at an RMS level of 1."""
    center = math.sqrt(low_hz * high_hz)
    angle = 2.0 * math.pi * center / RATE
    alpha = math.sin(angle) * (high_hz - low_hz) / center / 2.0
    b0, a1, a2 = alpha / (1.0 + alpha), -2.0 * math.cos(angle) / (1.0 + alpha), (1.0 - alpha) / (1.0 + alpha)
    track = [rng.uniform(-1.0, 1.0) for _ in range(count)]
    for _ in range(2):
        out, x1, x2, y1, y2 = [], 0.0, 0.0, 0.0, 0.0
        for x in track:
            y = b0 * (x - x2) - a1 * y1 - a2 * y2
            x1, x2, y1, y2 = x, x1, y, y1
            out.append(y)
        track = out
    rms = math.sqrt(sum(v * v for v in track) / count)
    return [v / rms for v in track]


def rifle_report(variant):
    """One rifle shot, as (left, right): a crack, a deep falling punch, the barrel ringing, and a long blast of noise
    shaped by SHOT_BANDS with a few echoes in it, all pushed into saturation so it sounds too big for the speaker.
    Each variant has its own noise, punch, ring and echoes, so a string of shots doesn't sound like a recording.
    """
    rng = random.Random(100 + variant)
    count = int(3.4 * RATE)

    # Echoes: swells in the blast, each with a quick rise and a slower fall.
    echoes = [(at + rng.uniform(-0.03, 0.03), gain * rng.uniform(0.7, 1.2)) for at, gain in ((0.19, 0.5), (0.36, 0.5), (0.58, 0.6))]
    swell = []
    for i in range(count):
        t = i / RATE
        swell.append(1.0 + sum(gain * min(1.0, (t - at) / 0.012) * math.exp(-(t - at) / 0.07) for at, gain in echoes if t > at))

    left, right = [0.0] * count, [0.0] * count
    for low_hz, high_hz, levels, width in SHOT_BANDS:
        trim = rng.uniform(-1.5, 1.5)
        middle = band_noise(rng, count, low_hz, high_hz)
        side = band_noise(rng, count, low_hz, high_hz) if width else None
        scale = 1.0 / math.sqrt(1.0 + width * width)
        point = 0
        for i in range(count):
            t = i / RATE
            while point < len(SHOT_TIMES) - 2 and t >= SHOT_TIMES[point + 1]:
                point += 1
            x = (t - SHOT_TIMES[point]) / (SHOT_TIMES[point + 1] - SHOT_TIMES[point])
            level = 10.0 ** ((levels[point] + (levels[point + 1] - levels[point]) * x + trim) / 20.0) * swell[i] * scale
            spread = side[i] * width if side else 0.0
            left[i] += (middle[i] + spread) * level
            right[i] += (middle[i] - spread) * level

    # What hits first is the same in both ears: the punch, dropping in pitch, the ringing barrel, and the crack.
    punch_hz, punch_decay, phase = rng.uniform(125, 160), rng.uniform(0.07, 0.10), 0.0
    front = []
    for i in range(int(0.6 * RATE)):
        t = i / RATE
        phase += 2.0 * math.pi * (44 + punch_hz * math.exp(-t / 0.035)) / RATE
        front.append(0.75 * math.sin(phase) * min(1.0, t / 0.001) * math.exp(-t / punch_decay))
    tuning = rng.uniform(0.93, 1.07)
    barrel = ring([rng.uniform(-1.0, 1.0) for _ in range(int(0.004 * RATE))],
        [(470 * tuning, 0.045, 0.7), (815 * tuning, 0.035, 0.8), (1390 * tuning, 0.020, 0.6), (2270 * tuning, 0.012, 0.5)], tail=0.25)
    top = max(abs(v) for v in barrel)
    crack_decay = rng.uniform(0.006, 0.010)
    crack = high_pass([rng.uniform(-1.0, 1.0) * 1.3 * math.exp(-i / RATE / crack_decay) for i in range(int(0.08 * RATE))], 0.8)
    front = mix(front, [v * 0.30 / top for v in barrel], crack)

    for channel in (left, right):
        for i, value in enumerate(front):
            channel[i] += value
        for i in range(count):
            fade = min(1.0, (count - i) / (0.3 * RATE))
            channel[i] = math.tanh(1.5 * channel[i]) * fade
    return low_pass(left, 13000, 1), low_pass(right, 13000, 1)


def casing_clink():
    """An empty brass case hitting the ground: a tiny tap that rings bright and thin. The modes aren't harmonics of each
    other, as in any short tube, which is what makes it sound like metal rather than a bell."""
    rng = random.Random(21)  # Its own random stream, so it doesn't change the other sounds.
    tap = [rng.uniform(-1.0, 1.0) * math.exp(-i / RATE / 0.0004) for i in range(int(0.002 * RATE))]
    body = ring(tap, [(2950, 0.040, 0.55), (4720, 0.055, 0.8), (6880, 0.035, 0.6), (9650, 0.020, 0.45), (12400, 0.010, 0.3)], tail=0.3)
    return [v * min(1.0, (len(body) - i) / (0.05 * RATE)) for i, v in enumerate(body)]


BODY_THUDS = 6


def body_thud(variant):
    """One part of a body in armour hitting the ground: a single dull knock. The game plays one for each part that lands,
    so a fall is made of several. Nearly all of it is a falling thump below 120 Hz; a little low-mid gives it flesh and a
    trace of rustle is the suit. Each variant has its own pitch, length and noise.
    """
    rng = random.Random(300 + variant)
    count = int(rng.uniform(0.20, 0.26) * RATE)
    low, drop, decay = rng.uniform(34, 46), rng.uniform(30, 60), rng.uniform(0.040, 0.055)
    out, phase = [], 0.0
    for i in range(count):
        t = i / RATE
        phase += 2.0 * math.pi * (low + drop * math.exp(-t / 0.025)) / RATE
        out.append(math.sin(phase) * min(1.0, t / 0.003) * math.exp(-t / decay))
    for low_hz, high_hz, level, fade in ((90, 250, -17, 0.028), (250, 500, -23, 0.022), (500, 1500, -30, 0.018), (1500, 8000, -31, 0.022)):
        gain = 10.0 ** ((level + rng.uniform(-2.5, 2.5)) / 20.0)
        for i, value in enumerate(band_noise(rng, count, low_hz, high_hz)):
            t = i / RATE
            out[i] += value * gain * min(1.0, t / 0.002) * math.exp(-t / fade)
    return [math.tanh(1.6 * v) * min(1.0, (count - i) / (0.06 * RATE)) for i, v in enumerate(out)]


FOOTSTEPS = 6


def footstep(variant):
    """A boot coming down: one short, soft thud with a little grit. Each variant differs slightly in pitch and grit."""
    rng = random.Random(400 + variant)
    count = int(rng.uniform(0.12, 0.15) * RATE)
    low, drop, decay = rng.uniform(58, 72), rng.uniform(40, 65), rng.uniform(0.020, 0.027)
    out, phase = [], 0.0
    for i in range(count):
        t = i / RATE
        phase += 2.0 * math.pi * (low + drop * math.exp(-t / 0.012)) / RATE
        out.append(math.sin(phase) * min(1.0, t / 0.002) * math.exp(-t / decay))
    for low_hz, high_hz, level, fade in ((150, 400, -14, 0.016), (400, 1200, -20, 0.013), (1200, 5000, -27, 0.018)):
        gain = 10.0 ** ((level + rng.uniform(-2.0, 2.0)) / 20.0)
        for i, value in enumerate(band_noise(rng, count, low_hz, high_hz)):
            t = i / RATE
            out[i] += value * gain * min(1.0, t / 0.002) * math.exp(-t / fade)
    return [math.tanh(1.3 * v) * min(1.0, (count - i) / (0.04 * RATE)) for i, v in enumerate(out)]


def launcher_fire():
    """A rocket leaving its tube: a hollow thump and a rush of gas that falls away with it."""
    rng = random.Random(500)  # Its own random stream, as for the rest of the launcher's, so the other sounds stay as they were.
    count = int(1.6 * RATE)
    out, phase = [], 0.0
    for i in range(count):
        t = i / RATE
        phase += 2.0 * math.pi * (46 + 95 * math.exp(-t / 0.05)) / RATE
        out.append(1.3 * math.sin(phase) * min(1.0, t / 0.002) * math.exp(-t / 0.13))
    for low_hz, high_hz, gain, attack, decay in ((120, 400, 0.5, 0.004, 0.30), (400, 1200, 0.45, 0.01, 0.24), (1200, 4500, 0.32, 0.015, 0.20), (4500, 11000, 0.14, 0.02, 0.12)):
        for i, value in enumerate(band_noise(rng, count, low_hz, high_hz)):
            t = i / RATE
            out[i] += value * gain * min(1.0, t / attack) * math.exp(-t / decay)
    out = [math.tanh(1.4 * v) for v in out]
    return [v * min(1.0, (count - i) / (0.2 * RATE)) for i, v in enumerate(out)]


def launcher_slide(rng, seconds, gain):
    track = band_noise(rng, int(seconds * RATE), 500, 2600)
    return [v * gain * math.sin(math.pi * i / len(track)) for i, v in enumerate(track)]


def launcher_clunk(gain):
    return mix([v * gain for v in click(1.0)], tone(0.16, 190, 95, 0.045, gain), tone(0.12, 640, 610, 0.02, 0.35 * gain))


def launcher_load():
    """A rocket pushed onto the tray: the two clips give, one just after the other, and spring back round it."""
    ring_out = [v * 0.25 for v in tone(0.22, 1480, 1440, 0.05, 0.5)]
    return mix(launcher_clunk(0.9), offset([v * 0.6 for v in click(1.0)], 0.018), offset(ring_out, 0.02), offset(launcher_slide(random.Random(501), 0.1, 0.2), 0.02))


def launcher_feed():
    """Timed to the feed after a shot, 0.48 s long (Player/LauncherAnimation.cpp): the sleeve turns on its ratchet, the
    tray drops its rocket into the breech, and the sleeve slams shut."""
    rng = random.Random(505)
    ratchet = mix(*[offset([v * 0.22 for v in click(0.8)], 0.012 + 0.018 * i) for i in range(6)])
    return mix(ratchet, launcher_slide(rng, 0.12, 0.2), offset(launcher_clunk(0.7), 0.22), offset(launcher_slide(rng, 0.14, 0.16), 0.33), offset(launcher_clunk(1.0), 0.475))


def rocket_flight():
    """The motor: a rough roar that loops, its end faded into its start."""
    rng = random.Random(502)
    count, seam = int(2.0 * RATE), int(0.25 * RATE)
    out = [0.0] * (count + seam)
    for low_hz, high_hz, gain in ((70, 200, 0.55), (200, 700, 0.5), (700, 2400, 0.3), (2400, 7000, 0.12)):
        for i, value in enumerate(band_noise(rng, count + seam, low_hz, high_hz)):
            out[i] += value * gain
    out = [math.tanh(v) for v in out]
    return [out[i] * math.sqrt(i / seam) + out[count + i] * math.sqrt(1.0 - i / seam) if i < seam else out[i] for i in range(count)]


def rocket_explosion():
    """Bigger and drier than the grenade's: a hard crack over a long falling thump, with debris coming down after."""
    rng = random.Random(503)
    count = int(2.6 * RATE)
    out, phase = [], 0.0
    for i in range(count):
        t = i / RATE
        phase += 2.0 * math.pi * (30 + 100 * math.exp(-t / 0.09)) / RATE
        out.append(1.6 * math.sin(phase) * min(1.0, t / 0.001) * math.exp(-t / 0.35))
    for low_hz, high_hz, gain, decay in ((60, 200, 0.7, 0.55), (200, 800, 0.6, 0.35), (800, 3000, 0.5, 0.16), (3000, 10000, 0.45, 0.05)):
        for i, value in enumerate(band_noise(rng, count, low_hz, high_hz)):
            out[i] += value * gain * math.exp(-i / RATE / decay)
    for _ in range(26):
        at, size = rng.uniform(0.35, 1.7), rng.uniform(0.02, 0.09)
        for i, value in enumerate(ring([rng.uniform(-1.0, 1.0) for _ in range(60)], [(rng.uniform(500, 2600), 0.008, 0.5)], tail=0.05)):
            if int(at * RATE) + i < count:
                out[int(at * RATE) + i] += value * size
    return [math.tanh(1.7 * v) * min(1.0, (count - i) / (0.5 * RATE)) for i, v in enumerate(out)]


def normalize(track, peak=0.9):
    top = max(abs(v) for v in track) or 1.0
    return [v * peak / top for v in track]


# Peak levels for sounds that shouldn't be as loud as the rest: a casing is small, footsteps never stop, and the scope is
# used constantly and is right at the ear.
PEAKS = {"S_CasingBounce": 0.5, "S_WeaponSwitch": 0.4, "S_RocketFlight": 0.6, "S_RifleDryFire": 0.5, "S_ZoomIn": 0.4, "S_ZoomOut": 0.4, "S_LobbyJoin": 0.45, "S_LobbyReady": 0.45,
    **{f"S_Footstep{variant}": 0.45 for variant in range(1, FOOTSTEPS + 1)}}


def write_wav(name, track):
    """Writes a mono track, or a (left, right) pair as stereo."""
    os.makedirs(OUT_DIR, exist_ok=True)
    path = os.path.join(OUT_DIR, f"{name}.wav")
    channels = track if isinstance(track, tuple) else (track,)
    # Normalized together, so a stereo sound keeps its balance.
    data = normalize([v for frame in zip(*channels) for v in frame], PEAKS.get(name, 0.9))
    with wave.open(path, "wb") as out:
        out.setnchannels(len(channels))
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(b"".join(struct.pack("<h", int(max(-1.0, min(1.0, v)) * 32767)) for v in data))
    return path


def make_sounds():
    sounds = {}
    # Rifle reports: the rifle cycles through these.
    for variant in range(1, RIFLE_REPORTS + 1):
        sounds[f"S_RifleReport{variant}"] = rifle_report(variant)
    # Bolt cycling between shots: back, then forward.
    sounds["S_RifleCycle"] = mix(click(0.7), offset(click(0.9), 0.16), offset(tone(0.05, 300, 200, 0.02, 0.2), 0.16))
    # Dry fire: the striker falling on an empty chamber.
    sounds["S_RifleDryFire"] = mix(click(0.8), tone(0.03, 1900, 1500, 0.008, 0.25), offset(click(0.3), 0.04))
    sounds["S_ZoomIn"] = low_pass(scope_sound(zoom_in=True), 11000)
    sounds["S_ZoomOut"] = low_pass(scope_sound(zoom_in=False), 11000)
    sounds["S_CasingBounce"] = casing_clink()
    # Reload, timed to the reload animation: bolt up and back, magazine out, magazine in (it touches the well, then locks),
    # bolt home. The times are those of its keys (Player/ReloadAnimation.cpp, 1.3 s), stretched as it is to ReloadSeconds.
    stretch = 2.5 / 1.3
    sounds["S_RifleReload"] = mix(*[offset(track, seconds * stretch) for track, seconds in (
        (click(0.4), 0.13), (click(0.8), 0.24), (click(0.6), 0.32), (click(0.4), 0.66), (click(0.9), 0.76),
        (tone(0.05, 220, 150, 0.02, 0.35), 0.76), (click(1.0), 0.98), (tone(0.05, 300, 200, 0.02, 0.25), 0.98))])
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
    # Ragdolls landing: one of these at random for each body part.
    for variant in range(1, BODY_THUDS + 1):
        sounds[f"S_BodyThud{variant}"] = body_thud(variant)
    # Footsteps: each character cycles through these.
    for variant in range(1, FOOTSTEPS + 1):
        sounds[f"S_Footstep{variant}"] = footstep(variant)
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
    # Melee: a short, heavy whoosh, and the stock landing: a knock over a thud. Last, so the noise in the others stays as it was.
    sounds["S_MeleeSwing"] = high_pass([v * math.sin(math.pi * i / (0.2 * RATE)) ** 2 for i, v in enumerate(noise(0.2, 1.0, cutoff=0.15))], 0.985)
    sounds["S_MeleeHit"] = mix(tone(0.16, 170, 70, 0.05, gain=1.0), noise(0.08, 0.015, cutoff=0.35, gain=0.8), tone(0.05, 620, 540, 0.012, gain=0.4))
    # Lobby: two notes rising as someone joins, three quicker ones, higher, for ready.
    sounds["S_LobbyJoin"] = mix(tone(0.35, 440, 440, 0.12, gain=0.7), offset(tone(0.5, 660, 660, 0.16, gain=0.7), 0.13))
    sounds["S_LobbyReady"] = mix(*[offset(tone(0.4, hz, hz, 0.11, gain=0.6), 0.08 * i) for i, hz in enumerate((660, 880, 1320))])
    # The rocket launcher, and changing weapons: cloth and a sling, then the gun settling in the hands.
    sounds["S_LauncherFire"] = launcher_fire()
    sounds["S_LauncherLoad"] = launcher_load()
    sounds["S_LauncherFeed"] = launcher_feed()
    sounds["S_LauncherPickup"] = mix(click(0.9), tone(0.18, 170, 90, 0.05, 0.9), offset(click(0.7), 0.12), offset(tone(0.12, 260, 180, 0.03, 0.6), 0.12))
    sounds["S_RocketFlight"] = rocket_flight()
    sounds["S_RocketExplosion"] = rocket_explosion()
    rustle = random.Random(504)
    sounds["S_WeaponSwitch"] = mix([v * 0.16 * math.sin(math.pi * i / (0.4 * RATE)) for i, v in enumerate(band_noise(rustle, int(0.4 * RATE), 900, 4000))],
        offset(click(0.5), 0.12), offset(click(0.8), 0.42), offset(tone(0.06, 260, 190, 0.02, 0.4), 0.42))
    return sounds


LOOPS = ("S_RocketFlight",)
# These have real sounds now (import_effects.py). They're still made here, as the others' noise depends on it, but not imported.
REPLACED = ("S_ShieldBreak", "S_Headshot", "S_RifleReload", "S_ShieldHit", "S_BodyHit", "S_ShieldRecharge", "S_LowShieldBeep", "S_RifleCycle",
    "S_GrenadeThrow", "S_GrenadeBounce", "S_GrenadeStick", "S_GrenadeFuse", "S_GrenadeExplosion", "S_GrenadePickup",
    "S_WorldImpact", "S_Ricochet", "S_NearMiss", "S_MeleeSwing", "S_MeleeHit",
    "S_RifleDryFire", "S_WeaponSwitch", "S_LauncherPickup", "S_LobbyJoin", "S_LobbyReady")


def make_attenuation(name, inner_radius, falloff_distance, far_db=None, far_hz=None):
    """Full volume within inner_radius, then fading over falloff_distance: evenly to nothing, or with far_db by that many dB,
    each metre as much as the last to the ear, and no further beyond it. far_hz dulls it on the way, to that low-pass."""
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
    if far_db is not None:
        settings.set_editor_property("distance_algorithm", unreal.AttenuationDistanceModel.NATURAL_SOUND)
        settings.set_editor_property("falloff_mode", unreal.NaturalSoundFalloffMode.HOLD)
        settings.set_editor_property("dBAttenuationAtMax", far_db)
    if far_hz is not None:
        settings.set_editor_property("bAttenuateWithLPF", True)
        settings.set_editor_property("bEnableLogFrequencyScaling", True)
        settings.set_editor_property("LPFRadiusMin", inner_radius)
        settings.set_editor_property("LPFRadiusMax", inner_radius + falloff_distance)
        settings.set_editor_property("LPFFrequencyAtMin", 20000.0)
        settings.set_editor_property("LPFFrequencyAtMax", far_hz)
    asset.set_editor_property("attenuation", settings)
    unreal.EditorAssetLibrary.save_asset(path)
    return asset


M = 100.0
# Heard from end to end of the maps (112 m and 174 m), but how far off it was has to be plain.
report_attenuation = make_attenuation("SA_Report", 10 * M, 180 * M, far_db=-22.0, far_hz=2500.0)
impact_attenuation = make_attenuation("SA_Impact", 3 * M, 60 * M)
casing_attenuation = make_attenuation("SA_Casing", 2 * M, 15 * M)
footstep_attenuation = make_attenuation("SA_Footstep", 2 * M, 25 * M)


def attenuation_for(name):
    if name.startswith("S_RifleReport") or name in ("S_GrenadeExplosion", "S_RocketExplosion", "S_LauncherFire"):
        return report_attenuation
    if name.startswith("S_Footstep") or name in ("S_RifleReload", "S_LauncherLoad", "S_LauncherFeed", "S_WeaponSwitch"):
        return footstep_attenuation
    return casing_attenuation if name == "S_CasingBounce" else impact_attenuation


tasks = []
for name, track in make_sounds().items():
    if name in REPLACED or (len(sys.argv) > 1 and name not in sys.argv[1:]):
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
    sound.set_editor_property("attenuation_settings", attenuation_for(name))
    sound.set_editor_property("looping", name in LOOPS)
    # So the announcer turns it down. import_announcer.py makes the class, and gives it to the sounds there are by then.
    if attenuation_for(name) == report_attenuation and unreal.EditorAssetLibrary.does_asset_exist(f"{PACKAGE}/SCL_Gunfire"):
        sound.set_editor_property("sound_class_object", unreal.load_asset(f"{PACKAGE}/SCL_Gunfire"))
    # Short effects: keep the whole sound in memory instead of streaming it in on first play, uncompressed so the
    # first play has nothing to decode. They're small enough for that to cost little memory.
    sound.set_editor_property("loading_behavior", unreal.SoundWaveLoadingBehavior.FORCE_INLINE)
    sound.set_editor_property("sound_asset_compression_type", unreal.SoundAssetCompressionType.PCM)
    unreal.EditorAssetLibrary.save_asset(path)
    created.append(name)

RESULT = f"{len(created)} sounds in {PACKAGE}: {', '.join(created)}"
RESULT
