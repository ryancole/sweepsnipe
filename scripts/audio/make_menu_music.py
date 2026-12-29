# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "scipy"]
# ///
"""The first version of the main menu's music: a chant in E Dorian over low strings, piano and a distant drum.

    uv run --script scripts/audio/make_menu_music.py [out.wav] [--stems]

The game now plays these same notes as made in monody (loop_menu_music.py), with 28 more bars before the end. Its chant is sung
by a choir (make_chant.py), which reads its notes from here.
Everything is synthesized here, from the notes below, so no outside audio is used and the tune is our own. Without a path
it writes src/SweepSnipe/Saved/Music/MenuMusicSketch.wav.
--stems also writes each instrument on its own, next to it.

The piece is a circle: whatever rings past the end (notes, the hall) is added to the start, so it loops without a seam.
Every singer and string player is a separate voice, with their own tuning, timing, vibrato, tone and place in the hall.
"""
import os
import sys
import wave
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from scipy.signal import butter, sosfilt

RATE = 48000
CONTROL = 200  # Hz: how often pitch, vowel and loudness are worked out.
BEAT = 60.0 / 56.0
BARS = 42
LENGTH = round(BARS * 4 * BEAT * RATE)

# ---- The notes ----
# "pitch:beats:syllable", or "-:beats" for a rest. A note without a syllable carries on the last one. Bars have 4 beats.

# The four phrases of the chant. They open with a leap of a fifth, circle the B, and only come home to E at the end of 2 and 4.
P1 = "E3:1.5:o B3:2.5:ma C#4:.5 B3:1 A3:1:ne G3:.5 A3:1 B3:3:a -:1"
P2 = "B3:1:ne A3:.5 G3:.5 A3:1.5:do F#3:1:mi D3:1:no E3:.5 F#3:1 E3:4:a -:1"
P3 = "B3:1.5:a D4:2:ne C#4:.5 A3:1 B3:3:ma G3:1:lu A3:.5 B3:.5 A3:1:e -:1"
P4 = "G3:1:me A3:.5 B3:.5 E4:2.5:a D4:.5 B3:1.5 C#4:.5 A3:1:no G3:.5 F#3:1.5:o E3:5:ma -:1"

# The second voice under each note of the chant: mostly a fifth below, closing to a unison at the cadences.
ORGANUM = {"B3": "E3", "C#4": "F#3", "D4": "G3", "A3": "D3", "G3": "D3", "F#3": "D3", "E4": "B3", "E3": "E3", "D3": "D3"}

# Basses, cellos, violas, second violins.
CHORDS = {
    "Em": ("E1", "B2", "G3", "E4"),
    "D/E": ("E1", "A2", "F#3", "D4"),
    "A/E": ("E1", "A2", "E3", "C#4"),
    "G": ("G1", "B2", "G3", "D4"),
    "D": ("D2", "A2", "F#3", "D4"),
    "A": ("A1", "A2", "E3", "C#4"),
    "A/C#": ("C#2", "A2", "E3", "C#4"),
    "Bm": ("B1", "B2", "F#3", "D4"),
}
UNDER_CHANT = [("G", 4), ("Em", 4), ("A", 4), ("Em", 4), ("G", 2.5), ("A", 1.5), ("D", 2), ("A/E", 2), ("Em", 4)]
INTERLUDE = [("Em", 4), ("D/E", 4), ("A/E", 4), ("Em", 4), ("G", 4), ("D", 4), ("A/C#", 4), ("Bm", 4)]
AFTER = [("G", 4), ("A", 4)]


def chord_line(chords, part):
    return " ".join(f"{CHORDS[name][part]}:{beats}" for name, beats in chords)


def organum(line):
    """Notes that come out the same as the one before are held."""
    out = []
    for token in line.split():
        parts = token.split(":")
        parts[0] = ORGANUM.get(parts[0], parts[0])
        if out and len(parts) == 2 and parts[0] == out[-1][0] and parts[0] != "-":
            out[-1][1] = str(float(out[-1][1]) + float(parts[1]))
        else:
            out.append(parts)
    return " ".join(":".join(parts) for parts in out)


# (instrument, players, first bar, notes, loudness). Loudness is relative, and also sets how bright it is (1 is full voice).
LINES = [
    # Alone.
    ("tenor", 9, 1, P1, 0.62), ("bass", 5, 1, P1, 0.5),
    ("tenor", 11, 4, P2, 0.62), ("bass", 6, 4, P2, 0.55),
    # Over a drone, then in two voices.
    ("tenor", 13, 7, P1, 0.7), ("bass", 8, 7, P1, 0.6),
    ("tenor", 13, 10, P2, 0.7), ("bass", 9, 10, organum(P2), 0.6),
    ("tenor", 13, 13, P3, 0.76), ("bass", 9, 13, organum(P3), 0.66),
    ("tenor", 14, 16, P4, 0.82), ("bass", 10, 16, organum(P4), 0.7),
    # Distant, through the interlude.
    ("bass", 8, 24, "G2:4:u D3:4:o C#3:4:u B2:3.5:o -:.5", 0.42),
    # Everyone.
    ("tenor", 16, 28, P3, 0.74), ("bass", 8, 28, organum(P3), 0.58), ("bass", 8, 28, "G2:4:o E2:4 A2:3:a -:1", 0.5),
    ("tenor", 16, 31, P4, 0.84), ("bass", 8, 31, organum(P4), 0.66), ("bass", 8, 31, "E2:4:a G2:2.5 A2:1.5 D3:2:o A2:2 E2:3:a -:1", 0.56),
    # And back to where it began.
    ("tenor", 11, 37, P1, 0.66), ("bass", 7, 37, P1, 0.55),
    ("tenor", 9, 40, P2, 0.58), ("bass", 5, 40, P2, 0.5),

    ("cello", 6, 4, "E2:11 -:1", 0.22),
    ("cello", 6, 7, "E2:12 E2:11 -:1", 0.4), ("cello", 5, 7, "-:2 B2:10 B2:4 A2:4 B2:3 -:1", 0.32), ("contrabass", 4, 7, "E1:12 E1:12", 0.32),
    ("contrabass", 4, 13, chord_line(UNDER_CHANT, 0), 0.5), ("cello", 7, 13, chord_line(UNDER_CHANT, 1), 0.48),
    ("viola", 7, 13, chord_line(UNDER_CHANT, 2), 0.36),
    ("contrabass", 5, 20, chord_line(INTERLUDE, 0), 0.52), ("cello", 8, 20, chord_line(INTERLUDE, 1), 0.52),
    ("viola", 8, 20, chord_line(INTERLUDE, 2), 0.46), ("violin", 9, 20, chord_line(INTERLUDE, 3), 0.36),
    ("violin", 10, 24, "B4:4 A4:3 F#4:1 A4:2 C#5:2 D5:3 B4:1", 0.4),
    ("contrabass", 6, 28, chord_line(UNDER_CHANT, 0), 0.72), ("cello", 9, 28, chord_line(UNDER_CHANT, 1), 0.7),
    ("viola", 8, 28, chord_line(UNDER_CHANT, 2), 0.62), ("violin", 9, 28, chord_line(UNDER_CHANT, 3), 0.55),
    ("violin", 11, 28, "B4:4 G4:4 A4:2 C#5:2 E5:4 D5:2.5 C#5:1.5 A4:4 G4:4", 0.62),
    ("contrabass", 5, 35, chord_line(AFTER, 0), 0.45), ("cello", 7, 35, chord_line(AFTER, 1), 0.45),
    ("viola", 7, 35, chord_line(AFTER, 2), 0.38), ("violin", 8, 35, "B4:4 A4:3.5 -:.5", 0.3),
    ("cello", 6, 37, "E2:12 E2:7 -:1", 0.32), ("cello", 5, 37, "B2:11 -:1", 0.24), ("contrabass", 4, 37, "E1:11 -:1", 0.26),
]

# (bar, beat, pitch, loudness)
PIANO = [
    (20, 0, "E2", .5), (20, 0, "B2", .36), (20, 1, "B4", .62), (20, 2, "F#4", .5), (20, 2.5, "G4", .54),
    (21, 0, "A4", .58), (21, 3, "D4", .42),
    (22, 0, "A2", .46), (22, 1, "C#5", .62), (22, 2, "B4", .5), (22, 2.5, "A4", .48), (22, 3.5, "E4", .4),
    (23, 0, "G4", .54), (23, 2, "E4", .42),
    (24, 0, "G2", .5), (24, 0, "D3", .36), (24, 1, "B4", .62), (24, 2, "D5", .6), (24, 2.5, "B4", .5),
    (25, 0, "A4", .6), (25, 1.5, "F#4", .46), (25, 3, "D4", .42), (25, 0, "D2", .44),
    (26, 0, "C#3", .46), (26, 1, "E4", .46), (26, 1.5, "A4", .52), (26, 2, "C#5", .62), (26, 3.5, "E5", .56),
    (27, 0, "D5", .62), (27, 0, "B2", .48), (27, 2, "B4", .5), (27, 3, "F#4", .44),
    (28, 0, "G1", .6), (28, 0, "G2", .5), (29, 0, "E2", .5), (29, 2, "B4", .5), (29, 2.5, "E5", .52), (30, 0, "A1", .56), (30, 3, "C#5", .5),
    (31, 0, "E1", .72), (31, 0, "E2", .66), (31, 2, "B4", .56), (31, 3, "E5", .6), (32, 0, "G1", .6), (32, 2.5, "A1", .58), (33, 0, "D2", .56), (33, 2, "E2", .5),
    (34, 1, "B4", .56), (34, 2, "F#4", .48), (34, 2.5, "G4", .5),
    (35, 0, "G2", .42), (35, 1, "D5", .5), (35, 2, "B4", .44), (36, 0, "A4", .46), (36, 0, "A2", .38), (36, 2, "C#4", .36),
    (38, 3.5, "B4", .24), (39, 3, "F#4", .24), (39, 3.5, "G4", .24),
]

# (bar, beat, loudness)
DRUM = [(bar, beat, level) for bar in range(22, 28) for beat, level in ((0, .42), (2.5, .22))]
DRUM += [(bar, beat, level) for bar in range(28, 34) for beat, level in ((0, .7), (1.5, .3), (3, .4))]
DRUM += [(31, 0, .6), (34, 0, .5), (34, 2.5, .22), (35, 0, .3), (36, 0, .2)]

# How loud each is in the mix, and how much of it is heard from the hall instead of close by (0 to 1).
MIX = {
    "tenor": (1.0, 0.62), "bass": (0.95, 0.62), "contrabass": (0.8, 0.45), "cello": (0.85, 0.5), "viola": (0.7, 0.55),
    "violin": (0.52, 0.6), "piano": (0.9, 0.45), "drum": (0.8, 0.65),
}

# ---- Instruments ----

# Formants (Hz, dB, bandwidth in Hz) of sung vowels, for a tenor and a bass. "n" is a closed mouth: m, n and l.
VOWELS = {
    "tenor": {
        "a": ((650, 1080, 2650, 2900, 3250), (0, -6, -9, -10, -22), (80, 90, 120, 130, 140)),
        "e": ((430, 1650, 2550, 3000, 3500), (0, -13, -13, -15, -22), (70, 80, 100, 120, 120)),
        "i": ((300, 1800, 2700, 3150, 3500), (0, -16, -18, -20, -30), (50, 90, 100, 120, 120)),
        "o": ((430, 820, 2600, 2800, 3000), (0, -9, -14, -14, -26), (70, 80, 100, 130, 135)),
        "u": ((350, 640, 2650, 2850, 3300), (0, -15, -22, -20, -30), (50, 70, 100, 120, 120)),
        "n": ((260, 1000, 2200, 2700, 3300), (-6, -30, -34, -36, -42), (60, 150, 200, 200, 200)),
    },
    "bass": {
        "a": ((600, 1040, 2250, 2450, 2750), (0, -7, -11, -11, -20), (70, 80, 110, 120, 130)),
        "e": ((400, 1600, 2400, 2800, 3100), (0, -13, -11, -14, -20), (60, 80, 100, 120, 120)),
        "i": ((280, 1720, 2500, 2950, 3300), (0, -22, -18, -22, -28), (60, 90, 100, 120, 120)),
        "o": ((400, 750, 2400, 2600, 2900), (0, -10, -20, -20, -34), (60, 80, 100, 120, 120)),
        "u": ((340, 610, 2400, 2675, 2950), (0, -16, -30, -28, -36), (50, 80, 100, 120, 120)),
        "n": ((240, 950, 2100, 2600, 3100), (-6, -30, -36, -38, -42), (60, 150, 200, 200, 200)),
    },
}
# Where a string section's bodies ring (Hz, dB, width in octaves), and above what it gets dull (Hz).
BODIES = {
    "contrabass": (((100, 5, .6), (220, 3, .7), (600, -2, .8)), 900),
    "cello": (((110, 3, .5), (240, 5, .6), (480, 3, .5), (1300, 2, .8)), 1700),
    "viola": (((230, 4, .5), (420, 4, .5), (1100, 2, .7)), 2300),
    "violin": (((290, 3, .4), (470, 5, .4), (1000, 1, .6), (2700, 3, .6)), 3000),
}
# From left to right, -1 to 1, and how wide the section sits.
SEATS = {"tenor": (0.0, 0.75), "bass": (0.0, 0.85), "contrabass": (0.45, 0.2), "cello": (0.35, 0.25), "viola": (0.1, 0.25), "violin": (-0.45, 0.35)}
SEMITONES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


def hertz(name):
    octave = int(name[-1])
    return 440.0 * 2.0 ** ((SEMITONES[name[0]] + ("#" in name) + 12 * (octave + 1) - 69) / 12.0)


def smooth_noise(rng, count, hz):
    """Wanders slowly around 0, about 1 either way."""
    knots = max(4, int(count / CONTROL * hz) + 4)
    return np.interp(np.linspace(0, knots - 1, count), np.arange(knots), rng.normal(size=knots))


def ease(x):
    x = np.clip(x, 0.0, 1.0)
    return x * x * (3.0 - 2.0 * x)


def phrases(notes):
    """Splits a line at its rests: (start beat, [(pitch, beats, syllable)])."""
    out, current, beat, start = [], [], 0.0, 0.0
    for token in notes.split():
        pitch, beats, *syllable = token.split(":")
        if pitch == "-":
            if current:
                out.append((start, current))
            current = []
        else:
            if not current:
                start = beat
            current.append((hertz(pitch), float(beats), syllable[0] if syllable else ""))
        beat += float(beats)
    if current:
        out.append((start, current))
    return out


def vowel_gain(kind, vowel, freq, stretch, bright):
    centres, levels, widths = VOWELS[kind][vowel]
    gain = np.zeros_like(freq)
    for index, (centre, level, width) in enumerate(zip(centres, levels, widths)):
        # A choir is rounder than a soloist, and a quieter voice loses its upper formants first.
        level = level - (0.0, 0.0, 4.0, 5.0, 5.0)[index] - (1.0 - bright) * (0.0, 5.0, 13.0, 14.0, 15.0)[index]
        gain += 10.0 ** (level / 20.0) / np.sqrt(1.0 + ((freq - centre * stretch) / (width * 0.75)) ** 2)
    return gain * (1.0 / np.sqrt(1.0 + (freq / 4200.0) ** 6))


def body_gain(kind, freq, bright):
    peaks, dull = BODIES[kind]
    octave = np.log2(np.maximum(freq, 20.0))
    level = np.zeros_like(freq)
    for centre, gain, width in peaks:
        level += gain * np.exp(-0.5 * ((octave - np.log2(centre)) / width) ** 2)
    return 10.0 ** (level / 20.0) / (1.0 + (freq / (dull * (0.55 + 0.75 * bright))) ** 2)


def play_phrase(job):
    """One phrase by some players of a section. Returns (instrument, first sample, stereo sound)."""
    kind, players, playing, start_beat, notes, level, seed = job
    voice = kind in VOWELS
    lead, tail = 0.4, 1.2
    seconds = lead + sum(n[1] for n in notes) * BEAT + tail
    count = int(seconds * CONTROL)
    samples = int(seconds * RATE)
    clock = np.arange(count) / CONTROL
    fine = np.arange(samples, dtype=np.float64) / RATE
    out = np.zeros((2, samples), dtype=np.float32)
    seat, width = SEATS[kind]

    for player in playing:
        rng = np.random.default_rng((seed, player))
        late = rng.normal(0.0, 0.035 if voice else 0.05)
        # Where each note starts for this player.
        starts = lead + late + np.concatenate([[0.0], np.cumsum([n[1] for n in notes])]) * BEAT
        starts[1:-1] += rng.normal(0.0, 0.018, len(notes) - 1)
        starts[-1] += rng.normal(0.0, 0.07)

        # Pitch: slides into each note, then wavers and drifts around it.
        glide = rng.uniform(0.07, 0.13) if voice else rng.uniform(0.05, 0.1)
        pitch = np.full(count, np.log2(notes[0][0]))
        for index in range(1, len(notes)):
            step = np.log2(notes[index][0]) - np.log2(notes[index - 1][0])
            pitch += step * ease((clock - starts[index]) / glide + 0.5)
        if voice:
            pitch -= rng.uniform(0.0, 0.05) * np.exp(-np.maximum(clock - starts[0], 0.0) / 0.09)  # Scoops up into the first note.
        settled = np.zeros(count)
        for index in range(len(notes)):
            inside = (clock >= starts[index]) & (clock < starts[index + 1])
            settled[inside] = ease((clock[inside] - starts[index] - 0.25) / 0.9)
        depth = rng.uniform(5, 15) if voice else rng.uniform(5, 13)
        if kind == "contrabass":
            depth *= 0.5
        rate = rng.uniform(4.6, 5.7) if voice else rng.uniform(4.8, 6.0)
        wobble = np.cumsum(rate * (1.0 + 0.08 * smooth_noise(rng, count, 1.5))) / CONTROL + rng.uniform()
        cents = depth * settled * np.sin(2 * np.pi * wobble) + 5.0 * smooth_noise(rng, count, 0.8) + 2.0 * smooth_noise(rng, count, 9.0) + rng.normal(0.0, 5.0)
        f0 = 2.0 ** (pitch + cents / 1200.0)

        # Loudness: the phrase rises to its middle and falls away, and so does each longer note.
        begin, end = starts[0], starts[-1]
        attack = rng.uniform(0.16, 0.3) if voice else rng.uniform(0.5, 0.9)
        release = rng.uniform(0.3, 0.5) if voice else rng.uniform(0.5, 0.9)
        through = np.clip((clock - begin) / (end - begin), 0.0, 1.0)
        loud = ease((clock - begin) / attack) * ease((end + 0.15 - clock) / release + 0.35)
        loud *= 0.72 + 0.28 * np.sin(np.pi * through ** 0.85)
        for index, note in enumerate(notes):
            long = np.clip((note[1] - 1.0) / 2.0, 0.0, 1.0)
            inside = (clock >= starts[index]) & (clock < starts[index + 1])
            place = (clock[inside] - starts[index]) / (starts[index + 1] - starts[index])
            loud[inside] *= 1.0 + 0.16 * long * (np.sin(np.pi * place) - 0.3 * place)
            if index and not voice:
                loud *= 1.0 - 0.22 * np.exp(-((clock - starts[index]) / 0.07) ** 2)  # A change of bow.
        loud = np.maximum(loud, 0.0) * (1.0 + 0.06 * smooth_noise(rng, count, 3.0))
        bright = np.clip(level * (0.75 + 0.25 * loud) + rng.normal(0.0, 0.05), 0.1, 1.1)

        harmonics = int(min(8500.0, 5200.0 if kind == "contrabass" else 8500.0) / f0.min())
        stretch = rng.normal(1.0, 0.045)
        freq = f0[None, :] * np.arange(1, harmonics + 1)[:, None]
        if voice:
            gain = np.zeros_like(freq)
            weights = {}
            # The vowels sung, each fading into the next, through a closed mouth where the syllable has a consonant.
            vowel, previous = "a", None
            total = np.zeros(count)
            for index, note in enumerate(notes):
                if note[2]:
                    vowel = note[2][-1]
                since = ease((clock - starts[index]) / 0.11 + 0.5) if index else np.ones(count)
                until = 1.0 - ease((clock - starts[index + 1]) / 0.11 + 0.5) if index + 1 < len(notes) else np.ones(count)
                weights[vowel] = weights.get(vowel, 0.0) + np.minimum(since, until)
            shut = np.zeros(count)
            for index, note in enumerate(notes):
                if len(note[2]) > 1:
                    shut = np.maximum(shut, 0.92 * np.exp(-((clock - starts[index] + 0.03) / 0.055) ** 2))
            for name, weight in weights.items():
                total += weight
            for name, weight in weights.items():
                gain += vowel_gain(kind, name, freq, stretch, bright) * (weight / np.maximum(total, 1e-3) * (1.0 - shut))
            gain += vowel_gain(kind, "n", freq, stretch, bright) * shut
        else:
            gain = body_gain(kind, freq, bright) / np.arange(1, harmonics + 1)[:, None] ** 0.95
            # Where the bow touches: each player's own dips.
            gain *= 0.55 + 0.45 * np.abs(np.sin(np.pi * np.arange(1, harmonics + 1) * rng.uniform(0.09, 0.14)))[:, None] ** 0.5
        # No two harmonics are quite steady.
        gain *= 1.0 + 0.10 * np.stack([smooth_noise(rng, count, 4.0) for _ in range(harmonics)])
        gain *= loud * level

        # Sum the harmonics, a stretch at a time to stay in the cache.
        phase = np.cumsum(np.interp(fine, clock, f0)) / RATE + rng.uniform()
        offsets = np.exp(2j * np.pi * rng.uniform(size=harmonics)) if not voice else np.exp(1j * rng.normal(0.0, 0.6, harmonics))
        mono = np.zeros(samples, dtype=np.float32)
        block = 16384
        for at in range(0, samples, block):
            piece = slice(at, min(at + block, samples))
            turn = np.exp(2j * np.pi * (phase[piece] % 1.0)).astype(np.complex64)
            spin = np.ones_like(turn)
            position = fine[piece] * CONTROL
            low = np.minimum(position.astype(np.int64), count - 2)
            part = np.clip(position - low, 0.0, 1.0).astype(np.float32)
            for index in range(harmonics):
                spin = spin * turn
                row = gain[index]
                if row[low[0]:low[-1] + 2].max() < 1e-6:
                    continue
                amount = row[low].astype(np.float32) * (1.0 - part) + row[low + 1].astype(np.float32) * part
                mono[piece] += amount * (spin.real * offsets[index].real - spin.imag * offsets[index].imag).astype(np.float32)

        # Breath, or the bow's rasp.
        band = (700.0, 5000.0) if voice else (400.0, 3500.0)
        hiss = sosfilt(butter(1, band, "bandpass", fs=RATE, output="sos"), rng.normal(size=samples)).astype(np.float32)
        mono += hiss * np.interp(fine, clock, loud).astype(np.float32) * level * (0.022 if voice else 0.012)

        spread = (player + 0.5) / players * 2.0 - 1.0
        angle = (np.clip(seat + width * spread * (1 if player % 2 else -1) + rng.normal(0, 0.05), -1, 1) + 1.0) * np.pi / 4.0
        out[0] += mono * np.cos(angle)
        out[1] += mono * np.sin(angle)
    # A bigger section is fuller more than it's louder.
    out /= players ** 0.5 * 2.6
    return kind, round((start_beat * BEAT - lead) * RATE), out


def piano_note(job):
    pitch, level, seed = job
    rng = np.random.default_rng((5, seed))
    f0 = hertz(pitch)
    seconds = 9.0
    t = np.arange(int(seconds * RATE)) / RATE
    stiff = 0.00022 * (f0 / 261.6) ** 1.1 + 0.00006
    out = np.zeros((2, len(t)))
    key = np.log2(f0 / 261.6)
    pan = np.clip(0.18 * key, -0.5, 0.5)
    for n in range(1, 40):
        freq = n * f0 * np.sqrt(1.0 + stiff * n * n)
        if freq > 7000.0:
            break
        # Soft hammers: the higher partials are weak, more so in a quiet note, and die first.
        strength = np.exp(-freq / (520.0 + 1500.0 * level)) / n ** 0.45 * (0.35 + 0.65 * abs(np.sin(np.pi * n / 8.0 + 0.2)))
        fast = 1.0 / (0.5 + 0.45 * 2 ** key + freq / 900.0)
        slow = fast * 4.5
        shape = 0.72 * np.exp(-t / (fast * 2.2)) + 0.28 * np.exp(-t / (slow * 1.6))
        for string in range(2):
            detune = 2.0 ** (rng.normal(0.0, 0.7) / 1200.0)
            wave_ = np.sin(2 * np.pi * freq * detune * t + rng.uniform(0, 2 * np.pi)) * shape * strength
            side = np.clip(pan + rng.uniform(-0.35, 0.35), -1, 1)
            out[0] += wave_ * np.cos((side + 1) * np.pi / 4)
            out[1] += wave_ * np.sin((side + 1) * np.pi / 4)
    knock = sosfilt(butter(2, (90.0, 700.0), "bandpass", fs=RATE, output="sos"), rng.normal(size=len(t))) * np.exp(-t / 0.025)
    out += knock * 0.25
    out *= ease(t / 0.006) * ease((seconds - t) / 1.5)
    return (out * level ** 1.4 * 0.5).astype(np.float32)


def drum_hit(level, rng):
    """A big, soft drum a long way off."""
    t = np.arange(int(3.0 * RATE)) / RATE
    out = np.zeros(len(t))
    for ratio, gain, decay in ((1.0, 1.0, 0.75), (1.59, 0.35, 0.4), (2.14, 0.2, 0.28), (2.65, 0.1, 0.2)):
        freq = 52.0 * ratio * (1.0 + 0.22 * np.exp(-t / 0.045))
        out += gain * np.sin(2 * np.pi * np.cumsum(freq) / RATE) * np.exp(-t / decay)
    out += sosfilt(butter(2, 420.0, "lowpass", fs=RATE, output="sos"), rng.normal(size=len(t))) * np.exp(-t / 0.05) * 1.2
    out *= ease(t / 0.008) * level
    return np.stack([out, out]).astype(np.float32)


def add_round(track, start, sound):
    """Adds sound at a sample of the piece, going round from its end to its start."""
    places = (start + np.arange(sound.shape[1])) % LENGTH
    track[:, places] += sound


def hall():
    """What a large stone hall answers to a clap: a few early echoes, then a tail that loses its highs first."""
    rng = np.random.default_rng(11)
    seconds = 7.0
    t = np.arange(int(seconds * RATE)) / RATE
    out = np.zeros((2, len(t)))
    edges = (40, 160, 400, 1000, 2200, 4500, 9000)
    lasts = (4.4, 4.6, 4.1, 3.3, 2.3, 1.3)  # Seconds to fall 60 dB.
    levels = (0.6, 1.0, 1.0, 0.85, 0.6, 0.35)
    shared = (0.95, 0.85, 0.6, 0.45, 0.35, 0.3)  # How alike the two ears hear it: the lows come from everywhere.
    for low, high, last, level, alike in zip(edges[:-1], edges[1:], lasts, levels, shared):
        shape = butter(2, (low, high), "bandpass", fs=RATE, output="sos")
        both = rng.normal(size=len(t))
        for side in range(2):
            heard = np.sqrt(alike) * both + np.sqrt(1.0 - alike) * rng.normal(size=len(t))
            out[side] += sosfilt(shape, heard) * level * 10.0 ** (-3.0 * t / last)
    out *= ease((t - 0.028) / 0.09)
    out /= np.sqrt((out ** 2).sum(axis=1, keepdims=True))
    for _ in range(14):
        at = rng.uniform(0.018, 0.1)
        out[rng.integers(2), int(at * RATE)] += rng.choice((-1, 1)) * 0.16 * np.exp(-at / 0.06)
    return out


def convolve_round(track, answer):
    padded = np.zeros((2, LENGTH))
    padded[:, :answer.shape[1]] = answer
    return np.fft.irfft(np.fft.rfft(track, axis=1) * np.fft.rfft(padded, axis=1), n=LENGTH, axis=1)


def equalize(track):
    """The final tone: nothing below hearing, a little less mud and boom, soft highs. In the frequency domain, so it goes round too."""
    freq = np.fft.rfftfreq(LENGTH, 1.0 / RATE)
    octave = np.log2(np.maximum(freq, 1.0))
    level = -2.5 * np.exp(-0.5 * ((octave - np.log2(300.0)) / 0.7) ** 2) - 1.0 * np.exp(-0.5 * ((octave - np.log2(2800.0)) / 0.8) ** 2)
    gain = 10.0 ** (level / 20.0) / np.sqrt(1.0 + (30.0 / np.maximum(freq, 0.01)) ** 6) / np.sqrt(1.0 + (freq / 11000.0) ** 4)
    return np.fft.irfft(np.fft.rfft(track, axis=1) * gain, n=LENGTH, axis=1)


def write_wav(path, track):
    dither = np.random.default_rng(3).triangular(-1, 0, 1, track.shape)
    data = np.clip(np.round(track * 32767.0 + dither), -32768, 32767).astype("<i2")
    with wave.open(path, "wb") as file:
        file.setnchannels(2)
        file.setsampwidth(2)
        file.setframerate(RATE)
        file.writeframes(data.T.tobytes())


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    path = os.path.abspath(args[0]) if args else os.path.join(root, "src", "SweepSnipe", "Saved", "Music", "MenuMusicSketch.wav")
    os.makedirs(os.path.dirname(path), exist_ok=True)

    jobs = []
    for line, (kind, players, bar, notes, level) in enumerate(LINES):
        for index, (beat, phrase) in enumerate(phrases(notes)):
            # A few players each, to share the work out evenly.
            for first in range(0, players, 3):
                jobs.append((kind, players, range(first, min(first + 3, players)), (bar - 1) * 4 + beat, phrase, level, 1000 * line + index))
    stems = {name: np.zeros((2, LENGTH), dtype=np.float32) for name in MIX}
    with ProcessPoolExecutor(max_workers=max(1, min(24, (os.cpu_count() or 2) - 4))) as pool:
        for kind, start, sound in pool.map(play_phrase, sorted(jobs, key=lambda job: -sum(n[1] for n in job[4]))):
            add_round(stems[kind], start, sound)
        rng = np.random.default_rng(5)
        for (bar, beat, _, _), sound in zip(PIANO, pool.map(piano_note, [(pitch, level, index) for index, (_, _, pitch, level) in enumerate(PIANO)])):
            add_round(stems["piano"], round((((bar - 1) * 4 + beat) * BEAT + rng.normal(0.0, 0.012)) * RATE), sound)
    for bar, beat, level in DRUM:
        add_round(stems["drum"], round(((bar - 1) * 4 + beat) * BEAT * RATE), drum_hit(level, rng))

    answer = hall()
    mixed = {}
    for name, (gain, wet) in MIX.items():
        dry = stems[name].astype(np.float64)
        mixed[name] = equalize(gain * (dry * (1.0 - wet) + convolve_round(dry, answer) * wet * 1.5))
    full = sum(mixed.values())
    # Rounds off the few highest peaks, and leaves room for the menu's own sounds.
    scale = 0.085 / np.sqrt(np.mean(full ** 2))
    full = np.tanh(full * scale * 1.1) / 1.1
    write_wav(path, full)
    if "--stems" in sys.argv:
        for name, track in mixed.items():
            write_wav(f"{os.path.splitext(path)[0]}_{name}.wav", np.clip(track * scale, -1, 1))
    print(f"{path}: {LENGTH / RATE:.1f} s, peak {20 * np.log10(np.abs(full).max()):.1f} dBFS")


if __name__ == "__main__":
    main()
