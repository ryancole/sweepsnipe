# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "scipy"]
# ///
"""The ambience of the maps: a stereo bed for each, sounds that come from places in it, and occasional one-off sounds.

    uv run --script scripts/audio/make_ambience.py [folder]

Everything is synthesized here, so no outside audio is used. Without a folder it writes src/SweepSnipe/Saved/Ambience, for
scripts/editor/import_ambience.py. Where each sound plays, how loud and how often is in USweepSnipeSettings::Maps.

Loops are circles: their noise is shaped as a whole in the frequency domain, and everything that changes over time comes
back to where it began, so they have no seam.

It ends by checking the rule that matters most: a footstep FAR_STEP metres off must stand out of the ambience. It fails if
one doesn't. The footsteps are the ones create_placeholder_audio.py leaves in Saved/PlaceholderAudio.
"""
import glob
import os
import sys

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, fftconvolve, sosfilt

RATE = 48000

# A footstep this far away, in metres, has to be this many dB above the ambience in the octave where it's plainest. That's
# its thump, which small speakers don't play, so it has to stand out somewhere above that too.
FAR_STEP = 18.0
MARGIN = 10.0
MARGIN_ABOVE_THUMP = 6.0
# SA_Footstep: full volume within 2 m, then evenly down to nothing over 25 m.
STEP_GAIN = 1.0 - (FAR_STEP - 2.0) / 25.0


# ---- Tools ----

def db(level):
    return 20.0 * np.log10(np.maximum(level, 1e-9))


def circular_noise(rng, seconds, shape):
    """Noise that loops. shape gives the gain at each frequency. RMS 1."""
    count = round(seconds * RATE)
    spectrum = np.fft.rfft(rng.standard_normal(count)) * shape(np.fft.rfftfreq(count, 1.0 / RATE))
    out = np.fft.irfft(spectrum, count)
    return out / np.sqrt(np.mean(out ** 2))


def band(low, high, slope=2.0):
    """A band with soft edges, falling off by about 6 dB per octave for each unit of slope."""
    def shape(hz):
        hz = np.maximum(hz, 1.0)
        return 1.0 / np.sqrt((1.0 + (low / hz) ** (2 * slope)) * (1.0 + (hz / high) ** (2 * slope)))
    return shape


def peak(centre, width):
    return lambda hz: np.exp(-0.5 * ((hz - centre) / width) ** 2)


def drift(rng, seconds, low, high, fastest):
    """A gain that wanders between low and high dB and loops. fastest: the shortest swing, in seconds."""
    count = round(seconds * RATE)
    t = np.arange(count) / count
    turns = np.arange(1, max(2, int(seconds / fastest)) + 1)
    wave = sum(rng.uniform(0.4, 1.0) / np.sqrt(k) * np.sin(2 * np.pi * (k * t + rng.random())) for k in turns)
    wave = (wave - wave.min()) / (wave.max() - wave.min())
    return 10.0 ** ((low + (high - low) * wave) / 20.0)


def stereo(rng, seconds, shape, width):
    """Two channels that share part of their noise: width 0 is mono, 1 unrelated."""
    middle = circular_noise(rng, seconds, shape)
    return np.stack([np.sqrt(1 - width) * middle + np.sqrt(width) * circular_noise(rng, seconds, shape) for _ in range(2)], axis=1)


def loop_tone(seconds, hz):
    """A sine, tuned to come round exactly."""
    count = round(seconds * RATE)
    return np.sin(2 * np.pi * round(hz * seconds) * np.arange(count) / count)


def hall(sound, seconds, dull, wet, rng):
    """A big room after a one-off sound."""
    count = round(seconds * RATE)
    t = np.arange(count) / RATE
    tail = sosfilt(butter(1, dull, fs=RATE, output="sos"), rng.standard_normal(count) * np.exp(-6.9 * t / seconds) * np.minimum(1.0, t / 0.02))
    tail /= np.sqrt(np.sum(tail ** 2))
    out = wet * fftconvolve(sound, tail)
    out[:len(sound)] += sound
    return out


def finish(sound, top):
    """A one-off sound at this peak, with silent ends."""
    ends = np.minimum(1.0, np.minimum(np.arange(len(sound)) / (0.004 * RATE), np.arange(len(sound))[::-1] / (0.15 * RATE)))
    sound = sound * ends
    return sound * top / np.abs(sound).max()


def groan(rng, seconds, pitch, partials):
    """Big metal under load: it sticks and slips, so its tone is rough and bends as the strain comes and goes."""
    count = round(seconds * RATE)
    t = np.arange(count) / RATE
    bend = 1.0 + 0.10 * np.sin(np.pi * t / seconds + rng.uniform(-0.4, 0.4)) + 0.015 * np.sin(2 * np.pi * rng.uniform(1.2, 2.2) * t)
    turn = 2 * np.pi * np.cumsum(pitch * bend) / RATE
    slip = 0.6 + 0.4 * np.sin(2 * np.pi * np.cumsum(rng.uniform(17, 25) * bend) / RATE) ** 3
    out = np.zeros(count)
    for index, ratio in enumerate(partials):
        swell = np.sin(np.pi * np.clip(t / seconds * rng.uniform(1.0, 1.25), 0, 1)) ** rng.uniform(1.5, 3.0)
        out += np.sin(turn * ratio + rng.uniform(0, 6.28)) * swell / (1 + index) ** 0.8
    grit = sosfilt(butter(2, [pitch * 3, pitch * 9], "bandpass", fs=RATE, output="sos"), rng.standard_normal(count))
    return (out + 0.25 * grit * np.sin(np.pi * t / seconds) ** 3) * slip


# ---- Farfield: an open valley around a derelict radio dish ----

def farfield_bed():
    """Wind over a valley. Its three heights swell apart from each other, so it never sounds like one filter opening."""
    rng, seconds = np.random.default_rng(101), 64.0
    low = stereo(rng, seconds, band(45, 120), 0.5) * drift(rng, seconds, -9, 0, 7)[:, None]
    middle = stereo(rng, seconds, band(220, 420), 0.7) * drift(rng, seconds, -20, -10, 5)[:, None]
    grass = stereo(rng, seconds, band(2200, 5200), 0.9) * drift(rng, seconds, -30, -17, 3)[:, None]
    return low + middle + grass


def farfield_larch():
    """Needles in the wind."""
    rng, seconds = np.random.default_rng(102), 29.0
    return circular_noise(rng, seconds, band(1500, 5000)) * drift(rng, seconds, -14, 0, 1.8) + 0.12 * circular_noise(rng, seconds, band(300, 900)) * drift(rng, seconds, -10, 0, 3)


def farfield_dish():
    """The wind blowing across the great dish: a few hollow notes that come and go."""
    rng, seconds = np.random.default_rng(103), 37.0
    return sum(gain * circular_noise(rng, seconds, peak(hz, 3.5)) * drift(rng, seconds, -22, 0, 5) for hz, gain in ((87, 1.0), (131, 0.7), (174, 0.45), (233, 0.25)))


def farfield_hum():
    """Something in the station still has power."""
    rng, seconds = np.random.default_rng(104), 11.0
    hum = sum(gain * loop_tone(seconds, hz) for hz, gain in ((100, 1.0), (200, 0.5), (300, 0.22), (400, 0.1), (600, 0.05)))
    return hum * drift(rng, seconds, -2, 0, 4) + 0.12 * circular_noise(rng, seconds, band(300, 1200))


def farfield_wire(rng, pitch):
    """A gust singing in a mast's guy wires."""
    seconds = rng.uniform(4.0, 5.5)
    count = round(seconds * RATE)
    t = np.arange(count) / RATE
    swell = np.sin(np.pi * t / seconds) ** 2
    turn = 2 * np.pi * np.cumsum(pitch * (1 + 0.06 * swell + 0.004 * np.sin(2 * np.pi * 3.1 * t))) / RATE
    air = sosfilt(butter(2, [pitch * 0.8, pitch * 1.6], "bandpass", fs=RATE, output="sos"), rng.standard_normal(count))
    return finish((np.sin(turn) + 0.4 * np.sin(1.498 * turn) + 0.8 * air) * swell, 0.25)


# ---- Drydock: a ship-repair hall ----

def drydock_bed():
    """The air of a very large room, the wind on its roof, and plant running somewhere behind the wall."""
    rng, seconds = np.random.default_rng(201), 61.0
    room = stereo(rng, seconds, band(45, 140), 0.4) * drift(rng, seconds, -5, 0, 9)[:, None]
    air = stereo(rng, seconds, band(250, 480), 0.8) * drift(rng, seconds, -17, -12, 8)[:, None]
    roof = stereo(rng, seconds, band(700, 1500), 0.9) * drift(rng, seconds, -36, -22, 4)[:, None]
    plant = sum(gain * loop_tone(seconds, hz) for hz, gain in ((49, 1.0), (49.4, 0.7), (98, 0.5), (147, 0.2)))
    return room + air + roof + 0.35 * (plant * drift(rng, seconds, -12, 0, 12))[:, None]


def drydock_water():
    """Water finding its way into the slip: a thin trickle of bubbles, each a short rising note."""
    rng, seconds = np.random.default_rng(202), 23.0
    count = round(seconds * RATE)
    out = np.zeros(count)
    for _ in range(int(seconds * 26)):
        length = rng.uniform(0.012, 0.05)
        t = np.arange(round(length * RATE)) / RATE
        hz = np.exp(rng.uniform(np.log(420), np.log(1700)))
        drop = np.sin(2 * np.pi * hz * (t + 2.5 * t ** 2)) * np.minimum(1, t / 0.002) * np.exp(-5 * t / length) * rng.uniform(0.1, 1.0) ** 2
        out[(rng.integers(count) + np.arange(len(t))) % count] += drop
    out /= np.sqrt(np.mean(out ** 2))
    return out * drift(rng, seconds, -6, 0, 2) + 0.4 * circular_noise(rng, seconds, band(500, 1800))


def drydock_lamp():
    """A lamp's ballast."""
    rng, seconds = np.random.default_rng(203), 7.0
    buzz = sum(loop_tone(seconds, 100 * k) / k ** 0.9 * (1.0 if k % 2 else 0.6) for k in range(1, 14))
    return buzz * drift(rng, seconds, -1.5, 0, 1)


def drydock_drip(rng, pitch):
    """One drop, into standing water, and the hall after it."""
    t = np.arange(round(0.09 * RATE)) / RATE
    drop = np.sin(2 * np.pi * pitch * (t + 1.6 * t ** 2)) * np.minimum(1, t / 0.0015) * np.exp(-t / 0.018)
    second = np.concatenate([np.zeros(round(rng.uniform(0.05, 0.08) * RATE)), 0.35 * drop])
    second[:len(drop)] += drop
    return finish(hall(second, 2.2, 2600, 0.5, rng), 0.3)


def drydock_chain(rng):
    """Hoist chain swaying: links leaning on each other, slow and low, nothing like the clicks of a reload."""
    out = np.zeros(round(3.6 * RATE))
    at = 0.1
    while at < 3.0:
        t = np.arange(round(0.35 * RATE)) / RATE
        size = np.sin(np.pi * at / 3.2) * rng.uniform(0.3, 1.0)
        base = rng.uniform(430, 620)
        link = sum(np.sin(2 * np.pi * base * ratio * t + rng.uniform(0, 6.28)) * np.exp(-t / fade) * gain for ratio, fade, gain in ((1, 0.09, 1.0), (2.32, 0.05, 0.5), (4.1, 0.025, 0.2)))
        start = round(at * RATE)
        out[start:start + len(t)] += (link * np.minimum(1, t / 0.006) * size)[:len(out) - start]
        at += rng.uniform(0.09, 0.42)
    return finish(hall(out, 2.8, 1500, 0.9, rng), 0.25)


# ---- Ropeway: a cableway above the clouds ----

def ropeway_bed():
    """Thin, high wind with nothing under it but air: less body than the valley's, and long gusts."""
    rng, seconds = np.random.default_rng(401), 67.0
    low = stereo(rng, seconds, band(60, 170), 0.6) * drift(rng, seconds, -10, 0, 8)[:, None]
    middle = stereo(rng, seconds, band(300, 620), 0.8) * drift(rng, seconds, -21, -9, 6)[:, None]
    thin = stereo(rng, seconds, band(1300, 2600), 0.9) * drift(rng, seconds, -34, -20, 4)[:, None]
    return low + middle + thin


def ropeway_rope():
    """A steel rope running over rollers: a steady whirr, with each splice in it a slow swell."""
    rng, seconds = np.random.default_rng(402), 19.0
    turn = sum(gain * loop_tone(seconds, hz) for hz, gain in ((74, 1.0), (111, 0.45), (148, 0.35), (223, 0.15)))
    whirr = circular_noise(rng, seconds, peak(340, 45)) + 0.5 * circular_noise(rng, seconds, peak(610, 60))
    return turn * drift(rng, seconds, -4, 0, 3) + 0.6 * whirr * drift(rng, seconds, -10, 0, 1.5)


def ropeway_wheel():
    """The winding engine idling under the floor."""
    rng, seconds = np.random.default_rng(403), 16.0
    beat = 0.75 + 0.25 * loop_tone(seconds, 0.75)
    return (loop_tone(seconds, 50) + 0.5 * loop_tone(seconds, 100) + 0.2 * loop_tone(seconds, 151)) * beat + 0.3 * circular_noise(rng, seconds, band(180, 420)) * drift(rng, seconds, -6, 0, 4)


# ---- Spillway: a reservoir going down two great drains ----

def spillway_bed():
    """Wind along a gorge, and the falls as they sound from everywhere: a low, steady roar."""
    rng, seconds = np.random.default_rng(501), 71.0
    roar = stereo(rng, seconds, band(70, 190), 0.6) * drift(rng, seconds, -4, 0, 9)[:, None]
    middle = stereo(rng, seconds, band(260, 520), 0.8) * drift(rng, seconds, -18, -10, 6)[:, None]
    spray = stereo(rng, seconds, band(1100, 2400), 0.9) * drift(rng, seconds, -32, -24, 5)[:, None]
    return roar + middle + spray


def spillway_falls():
    """Water sliding over a rim and dropping down a shaft, whose depth gives it a hollow note."""
    rng, seconds = np.random.default_rng(502), 31.0
    shaft = sum(gain * circular_noise(rng, seconds, peak(hz, 14)) for hz, gain in ((96, 1.0), (163, 0.6), (231, 0.35)))
    return shaft * drift(rng, seconds, -4, 0, 4) + 0.7 * circular_noise(rng, seconds, band(240, 900)) * drift(rng, seconds, -3, 0, 1.5)


def spillway_vent():
    """Pressure waiting under a grating: breath, and a pipe humming."""
    rng, seconds = np.random.default_rng(503), 13.0
    return circular_noise(rng, seconds, band(350, 1100)) * drift(rng, seconds, -8, 0, 0.9) + 0.5 * (loop_tone(seconds, 62) + 0.4 * loop_tone(seconds, 124))


def vent_throw():
    """A vent letting go: a thump, a rush of air that climbs as someone leaves, and spray falling back. Not ambience: it
    tells everyone where someone is in the air, so it's loud and carries."""
    rng = np.random.default_rng(504)
    count = round(2.4 * RATE)
    t = np.arange(count) / RATE
    thump = np.sin(2 * np.pi * np.cumsum(38 + 70 * np.exp(-t / 0.05)) / RATE) * np.exp(-t / 0.16)
    noise = rng.standard_normal(count)
    rush = np.zeros(count)
    for centre in np.geomspace(180, 2600, 14):  # Each band has its moment, the low ones first.
        moment = 0.05 + 0.32 * np.log(centre / 180) / np.log(2600 / 180)
        part = sosfilt(butter(2, [centre * 0.8, centre * 1.25], "bandpass", fs=RATE, output="sos"), noise)
        part /= np.sqrt(np.mean(part ** 2))
        rush += part * np.minimum(1, t / 0.012) * np.exp(-0.5 * ((t - moment) / np.where(t < moment, 0.12, 0.28)) ** 2) * (180 / centre) ** 0.3
    fall = sosfilt(butter(2, [1800, 6000], "bandpass", fs=RATE, output="sos"), rng.standard_normal(count)) * np.exp(-0.5 * ((t - 1.15) / 0.3) ** 2)
    return finish(hall(1.6 * thump + 0.35 * rush + 0.25 * fall, 1.8, 1400, 0.35, rng), 0.8)


# ---- What there is ----

def make():
    """Name: (sound, the RMS of a loop or None). The game's volume for each source comes on top."""
    rng = np.random.default_rng(300)
    metal = ((1, 1.47, 2.09, 2.56, 3.9), (1, 1.36, 1.93, 3.1, 4.3), (1, 1.52, 2.24, 2.9, 4.7))
    sounds = {
        "S_FarfieldBed": (farfield_bed(), -39.0),
        "S_FarfieldLarch": (farfield_larch(), -51.0),
        "S_FarfieldDish": (farfield_dish(), -46.0),
        "S_FarfieldHum": (farfield_hum(), -46.0),
        "S_DrydockBed": (drydock_bed(), -35.0),
        "S_DrydockWater": (drydock_water(), -47.0),
        "S_DrydockLamp": (drydock_lamp(), -46.0),
        "S_RopewayBed": (ropeway_bed(), -40.0),
        "S_RopewayRope": (ropeway_rope(), -47.0),
        "S_RopewayWheel": (ropeway_wheel(), -46.0),
        "S_SpillwayBed": (spillway_bed(), -40.0),
        "S_SpillwayFalls": (spillway_falls(), -46.0),
        "S_SpillwayVent": (spillway_vent(), -48.0),
        "S_VentThrow": (vent_throw(), None),
    }
    for index, partials in enumerate(metal):
        sounds[f"S_FarfieldGroan{index + 1}"] = (finish(hall(groan(rng, (3.4, 4.2, 2.8)[index], (92, 71, 118)[index], partials), 1.4, 900, 0.5, rng), 0.3), None)
        sounds[f"S_DrydockCreak{index + 1}"] = (finish(hall(groan(rng, (2.6, 3.8, 3.2)[index], (64, 52, 83)[index], partials), 3.2, 700, 1.0, rng), 0.3), None)
        sounds[f"S_DrydockChain{index + 1}"] = (drydock_chain(rng), None)
    for index, pitch in enumerate((430, 540)):
        sounds[f"S_FarfieldWire{index + 1}"] = (farfield_wire(rng, pitch), None)
    for index, pitch in enumerate((820, 1010, 1240, 690)):
        sounds[f"S_DrydockDrip{index + 1}"] = (drydock_drip(rng, pitch), None)
    rng = np.random.default_rng(400)  # Its own, so the other maps' sounds stay as they are.
    for index, partials in enumerate(metal):
        sounds[f"S_RopewayGroan{index + 1}"] = (finish(hall(groan(rng, (4.6, 3.6, 5.2)[index], (58, 77, 49)[index], partials), 1.8, 800, 0.6, rng), 0.3), None)
    for index, pitch in enumerate((310, 385)):
        sounds[f"S_RopewayWire{index + 1}"] = (farfield_wire(rng, pitch), None)
    rng = np.random.default_rng(500)
    for index, partials in enumerate(metal):
        sounds[f"S_SpillwayGroan{index + 1}"] = (finish(hall(groan(rng, (4.2, 5.4, 3.8)[index], (54, 43, 68)[index], partials), 2.6, 600, 0.9, rng), 0.3), None)
    return {name: (sound if level is None else sound * 10 ** (level / 20) / np.sqrt(np.mean(sound ** 2)), level) for name, (sound, level) in sounds.items()}


# ---- The check ----

OCTAVES = (125, 250, 500, 1000, 2000, 4000, 8000)


def loudness(sound, rate, centre):
    """The level of each 40 ms in an octave, both ears together."""
    sos = butter(3, [centre / 2 ** 0.5, centre * 2 ** 0.5], "bandpass", fs=rate, output="sos")
    out = sosfilt(sos, sound.reshape(len(sound), -1), axis=0) ** 2
    size = round(0.04 * rate)
    out = np.concatenate([out, np.zeros((-len(out) % size, out.shape[1]))])
    return np.sqrt(out.reshape(-1, size, out.shape[1]).mean(axis=(1, 2)))


def check(sounds, steps):
    """Each footstep against the ambience at its loudest (all but 5% of the time), with the bed alone and beside each loop."""
    good = True
    heard = np.array([[db(loudness(step, rate, hz).max() * STEP_GAIN) for hz in OCTAVES] for rate, step in steps])
    print(f"\nFootstep at {FAR_STEP:.0f} m, dB per octave {OCTAVES}: {np.round(heard.mean(axis=0)).astype(int)}")
    for place in ("Farfield", "Drydock", "Ropeway", "Spillway"):
        bed = np.array([np.percentile(loudness(sounds[f"S_{place}Bed"][0], RATE, hz), 95) for hz in OCTAVES])
        for name, (sound, level) in sounds.items():
            if level is None or not name.startswith(f"S_{place}"):
                continue
            other = 0 if name.endswith("Bed") else np.array([np.percentile(loudness(sound, RATE, hz), 95) for hz in OCTAVES])
            total = db(np.sqrt(bed ** 2 + other ** 2))
            margin = (heard - total).max(axis=1).min()
            above = (heard - total)[:, 1:].max(axis=1).min()
            enough = margin >= MARGIN and above >= MARGIN_ABOVE_THUMP
            good &= bool(enough)
            print(f"  {name:18} {np.round(total).astype(int)}  the faintest step stands out by {margin:.1f} dB, {above:.1f} without its thump{'' if enough else '  TOO LITTLE'}")
    return good


def main():
    saved = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "src", "SweepSnipe", "Saved")
    folder = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(saved, "Ambience")
    os.makedirs(folder, exist_ok=True)
    sounds = make()
    dither = np.random.default_rng(3)
    for name, (sound, level) in sounds.items():
        top = np.abs(sound).max()
        if top > 0.95:
            raise SystemExit(f"{name} clips")
        data = np.round(sound * 32767 + dither.triangular(-1, 0, 1, sound.shape))
        wavfile.write(os.path.join(folder, f"{name}.wav"), RATE, np.clip(data, -32768, 32767).astype("<i2"))
        seam = "" if level is None else f", step at the seam {db(np.abs(sound[0] - sound[-1]).max()):.0f} dB (largest inside {db(np.abs(np.diff(sound, axis=0)).max()):.0f})"
        print(f"{name:20} {len(sound) / RATE:5.1f} s, RMS {db(np.sqrt(np.mean(sound ** 2))):.0f}, peak {db(top):.0f} dBFS{seam}")

    steps = []
    for path in sorted(glob.glob(os.path.join(saved, "PlaceholderAudio", "S_Footstep*.wav"))):
        rate, step = wavfile.read(path)
        steps.append((rate, step / 32768.0))
    if not steps:
        raise SystemExit("Not checked against footsteps: run scripts/editor/create_placeholder_audio.py in the editor first")
    if not check(sounds, steps):
        raise SystemExit("The ambience hides footsteps: turn it down")


if __name__ == "__main__":
    main()
