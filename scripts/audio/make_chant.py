# /// script
# requires-python = "==3.11.*"
# dependencies = [
#     "torch==2.9.0", "torchaudio==2.9.0", "transformers==4.41.2", "numpy<2", "scipy", "soundfile", "pyworld", "librosa",
#     "accelerate", "einops", "omegaconf", "rotary_embedding_torch", "tqdm", "faster-whisper", "huggingface_hub",
# ]
# [tool.uv.sources]
# torch = { index = "pytorch" }
# torchaudio = { index = "pytorch" }
# [[tool.uv.index]]
# name = "pytorch"
# url = "https://download.pytorch.org/whl/cu128"
# explicit = true
# ///
"""Has a choir of invented voices sing the main menu's chant, for its project in monody (loop_menu_music.py).

    uv run --script scripts/audio/make_chant.py [tenor] [bass]

SoulX-Singer (Apache 2.0) sings the notes in make_menu_music.py, and those below, on this machine's GPU, in the voices of etc/audio/ChantVoices
(make_chant_voices.py). The first run downloads its code, and 2.8 GB for the model. This writes ChantTenors.wav and
ChantBasses.wav to src/SweepSnipe/Saved/Music: stereo, without any hall, starting at the music's first beat. Every phrase of
every singer is kept in Saved/Music/Chant and not sung again; delete the ones to redo.
"""
import os
import subprocess
import sys

import numpy as np
import soundfile as sf
from scipy.signal import butter, resample_poly, sosfilt

from make_menu_music import BEAT, LINES as FIRST_LINES, P1, P2, P3, P4, ease, organum, phrases

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SAVED = os.path.join(ROOT, "src", "SweepSnipe", "Saved")
CODE = os.path.join(SAVED, "SoulX-Singer")
REVISION = "e7cb72478bfd7fa67156db53bfc9a691cfcab314"

# The music has 70 bars, 5 minutes: the first version's 42, with 28 more before it returns to where it began.
BARS = 70
RETURN, MORE = 37, 28
# Two more phrases: one climbs to the high E, the other answers from there and comes home.
P5 = "B3:1:a C#4:.5 D4:1.5:ne E4:2:a D4:.5 C#4:.5 B3:1.5:lu A3:.5 B3:3:ma -:1"
P6 = "D4:1.5:do C#4:.5 B3:1:mi A3:1:ne B3:.5 G3:.5 A3:1.5:a F#3:1:no E3:3.5:a -:1"
# (part, unused, first bar, notes, loudness), as in make_menu_music.py. The singers' takes go by a line's place: add at the end.
LINES = [(part, players, bar + MORE if bar >= RETURN else bar, notes, level) for part, players, bar, notes, level in FIRST_LINES] + [
    # The basses alone, an octave down, then a drone under the tenors.
    ("bass", 0, 37, "E2:1.5:o B2:2.5:ma C#3:.5 B2:1 A2:1:ne G2:.5 A2:1 B2:3:a -:1", 0.55),
    ("tenor", 0, 40, P2, 0.6), ("bass", 0, 40, "E2:4:o E2:4:a E2:3:u -:1", 0.42),
    # In two voices.
    ("tenor", 0, 43, P5, 0.68), ("bass", 0, 43, organum(P5), 0.58),
    ("tenor", 0, 46, P6, 0.72), ("bass", 0, 46, organum(P6), 0.6),
    # Everyone, a second time.
    ("tenor", 0, 57, P3, 0.78), ("bass", 0, 57, organum(P3), 0.61), ("bass", 0, 57, "G2:4:o E2:4 A2:3:a -:1", 0.52),
    ("tenor", 0, 60, P4, 0.86), ("bass", 0, 60, organum(P4), 0.68), ("bass", 0, 60, "E2:4:a G2:2.5 A2:1.5 D3:2:o A2:2 E2:3:a -:1", 0.57),
]

# What the model works at: its sample rate, and samples and seconds per frame.
RATE, HOP = 24000, 480
FRAME = HOP / RATE
OUT_RATE = 48000
# Seconds of silence around a phrase, for its breath and its end.
LEAD, TAIL = 0.5, 0.7
# Seconds of the files after the music's end: the project's render needs them to hold what rings on (loop_menu_music.py).
RING = 13.0

# Who sings each part. The same voice twice is two singers: they differ in timing, vibrato and tuning.
SINGERS = {
    "tenor": ("tenor1_1", "tenor2_1", "tenor4_1", "tenor1_2", "tenor2_2", "bass3_1"),
    "bass": ("bass1_1", "bass3_1", "bass4_1", "bass1_2", "tenor4_1", "bass1_1"),
}
FILES = {"tenor": "ChantTenors.wav", "bass": "ChantBasses.wav"}

VOWELS = {"o": "AO1", "a": "AA1", "e": "EH1", "i": "IY1", "u": "UW1"}
CONSONANTS = {"m": "M", "n": "N", "d": "D", "l": "L"}
# What the voices' recordings say (make_chant_voices.py), and how.
SAID = [
    ("oh", "OW1"), ("holy", "HH-OW1-L-IY0"), ("morning", "M-AO1-R-N-IH0-NG"), ("we", "W-IY1"), ("are", "AA1-R"), ("all", "AO1-L"),
    ("alone", "AH0-L-OW1-N"), ("and", "AH0-N-D"), ("now", "N-AW1"), ("we", "W-IY1"), ("go", "G-OW1"), ("home", "HH-OW1-M"),
]


def joined(values):
    return " ".join(str(value) for value in values)


def semitone(hz):
    return 69.0 + 12.0 * np.log2(hz / 440.0)


def pitch_of(sound):
    """Hz for each frame, 0 where there's no pitch."""
    import pyworld
    return pyworld.harvest(sound.astype(np.float64), RATE, f0_floor=55, f0_ceil=500, frame_period=1000.0 * FRAME)[0]


def wander(rng, count, hz):
    knots = max(4, int(count * FRAME * hz) + 4)
    return np.interp(np.linspace(0, knots - 1, count), np.arange(knots), rng.normal(size=knots))


def score(notes, seed, first):
    """One phrase as one singer sings it: what the model takes, and its pitch in Hz for each frame."""
    rng = np.random.default_rng(seed)
    pitches = [semitone(note[0]) for note in notes]
    starts = np.concatenate([[0.0], np.cumsum([note[1] for note in notes])]) * BEAT
    starts += LEAD + (abs(rng.normal(0.0, 0.025)) if first else rng.normal(0.0, 0.025))
    starts[1:-1] += rng.normal(0.0, 0.02, len(starts) - 2)
    lasts = [starts[0], *np.diff(starts), TAIL]

    phonemes, syllable = ["<SP>"], None
    for note in notes:
        if note[2]:
            syllable = "en_" + "-".join([CONSONANTS[c] for c in note[2][:-1]] + [VOWELS[note[2][-1]]])
        phonemes.append(syllable)
    phonemes.append("<SP>")
    # 1 is a rest, 2 a new syllable, 3 one carried on.
    kinds = [1, *(2 if note[2] else 3 for note in notes), 1]

    count = int(sum(lasts) / FRAME)
    clock = np.arange(count) * FRAME
    glide = rng.uniform(0.09, 0.15)
    pitch = np.full(count, pitches[0])
    settled = np.zeros(count)
    for index, start in enumerate(starts[:-1]):
        if index:
            pitch += (pitches[index] - pitches[index - 1]) * ease((clock - start) / glide + 0.5)
        inside = (clock >= start) & (clock < starts[index + 1])
        settled[inside] = ease(clock[inside] - start - 0.5)
    pitch -= rng.uniform(0.1, 0.6) * np.exp(-np.maximum(clock - starts[0], 0.0) / 0.09)  # Scoops up into the first note.
    beat = np.cumsum(rng.uniform(4.6, 5.6) * (1.0 + 0.08 * wander(rng, count, 1.5))) * FRAME + rng.uniform()
    pitch += rng.uniform(0.04, 0.14) * settled * np.sin(2 * np.pi * beat)
    pitch += 0.06 * wander(rng, count, 0.8) + 0.03 * wander(rng, count, 7.0) + rng.normal(0.0, 0.04)
    hertz = 440.0 * 2.0 ** ((pitch - 69.0) / 12.0)
    hertz[(clock < starts[0]) | (clock > starts[-1])] = 0.0
    return {
        "duration": joined(round(x, 4) for x in lasts), "phoneme": joined(phonemes), "note_type": joined(kinds),
        "note_pitch": joined([0, *(round(p) for p in pitches), 0]), "f0": joined(np.round(hertz, 1)),
    }, hertz


class Choir:
    def __init__(self):
        if not os.path.isdir(CODE):
            subprocess.run(["git", "clone", "https://github.com/Soul-AILab/SoulX-Singer.git", CODE], check=True)
            subprocess.run(["git", "-C", CODE, "checkout", "--quiet", REVISION], check=True)
        sys.path.insert(0, CODE)
        import torch
        from faster_whisper import WhisperModel
        from huggingface_hub import hf_hub_download
        from soulxsinger.models.soulxsinger import SoulXSinger
        from soulxsinger.utils.data_processor import DataProcessor
        from soulxsinger.utils.file_utils import load_config
        self.torch = torch
        self.model = SoulXSinger(load_config(os.path.join(CODE, "soulxsinger", "config", "soulxsinger.yaml"))).cuda()
        weights = torch.load(hf_hub_download("Soul-AILab/SoulX-Singer", "model.pt"), weights_only=True, map_location="cpu")
        self.model.load_state_dict(weights["state_dict"])
        self.model.eval()
        self.data = DataProcessor(HOP, RATE, os.path.join(CODE, "soulxsinger", "utils", "phoneme", "phone_set.json"))
        self.listener = WhisperModel("base", device="cpu", compute_type="int8")
        self.voices = {}

    def voice(self, name):
        """A recording as the model wants it: which word is said when, on which note."""
        if name in self.voices:
            return self.voices[name]
        path = os.path.join(ROOT, "etc", "audio", "ChantVoices", f"{name}.wav")
        sound, rate = sf.read(path)
        sound = resample_poly(sound, RATE, rate) if rate != RATE else sound
        sound = sound * 0.1 / np.sqrt(np.mean(sound ** 2))
        hertz = pitch_of(sound)
        segments, _ = self.listener.transcribe(path, language="en", word_timestamps=True)
        heard = [word for segment in segments for word in segment.words]
        if len(heard) != len(SAID):
            raise SystemExit(f"{name} doesn't clearly say its words: {joined(word.word for word in heard)}")
        rows, at, end = [], 0.0, len(sound) / RATE
        for (_, phonemes), word in zip(SAID, heard):
            start = max(float(word.start), at)
            if start - at > 0.04:
                rows.append((start - at, "<SP>", 0, 1))
                at = start
            stop = min(max(float(word.end), at + 0.08), end)
            sung = hertz[int(at / FRAME):int(stop / FRAME)]
            sung = sung[sung > 0]
            rows.append((stop - at, "en_" + phonemes, round(float(semitone(np.median(sung)))) if len(sung) else 50, 2))
            at = stop
        if end - at > 0.04:
            rows.append((end - at, "<SP>", 0, 1))
        lasts, phonemes, pitches, kinds = zip(*rows)
        data = self.data.process({
            "duration": joined(lasts), "phoneme": joined(phonemes), "note_pitch": joined(pitches), "note_type": joined(kinds),
            "f0": joined(np.round(hertz, 1)),
        })
        data["waveform"] = self.torch.tensor(sound).float().cuda()[None, :data["mel2note"].shape[1] * HOP]
        self.voices[name] = data
        return data

    def sing(self, name, notes, seed, first):
        meta, hertz = score(notes, seed, first)
        self.torch.manual_seed(seed)
        with self.torch.no_grad():
            sound = self.model.infer({"prompt": self.voice(name), "target": self.data.process(meta)}, n_steps=32, cfg=3, control="melody")
        sound = sound.squeeze().cpu().numpy()
        sung = pitch_of(sound)
        count = min(len(sung), len(hertz))
        meant = hertz[:count] > 0
        both = meant & (sung[:count] > 0)
        cents = 1200.0 * np.abs(np.log2(sung[:count][both] / hertz[:count][both]))
        return sound, both.sum() / meant.sum(), np.median(cents), np.mean(cents > 60)


def main():
    folder = os.path.join(SAVED, "Music", "Chant")
    os.makedirs(folder, exist_ok=True)
    choir = None
    for kind in sys.argv[1:] or SINGERS:
        out = np.zeros((2, round((BARS * 4 * BEAT + RING) * OUT_RATE)))
        lines = [(index, line) for index, line in enumerate(LINES) if line[0] == kind]
        for singer, name in enumerate(SINGERS[kind]):
            rng = np.random.default_rng((8, singer, kind == "bass"))
            side = np.clip((singer - 2.5) / 2.5 * (0.75 if kind == "tenor" else -0.8) + rng.normal(0.0, 0.06), -1.0, 1.0)
            angle = (side + 1.0) * np.pi / 4.0
            for index, (_, _, bar, notes, level) in lines:
                for part, (beat, phrase) in enumerate(phrases(notes)):
                    start = (bar - 1) * 4 + beat
                    path = os.path.join(folder, f"{kind}{singer}_{name}_{index:02}_{part}.wav")
                    if not os.path.exists(path):
                        choir = choir or Choir()
                        sound, voiced, cents, off = choir.sing(name, phrase, 1000 * singer + 10 * index + part + 5 * (kind == "bass"), start == 0)
                        sf.write(path, sound, RATE, subtype="FLOAT")
                        note = "  CHECK" if voiced < 0.95 or cents > 20 or off > 0.06 else ""
                        print(f"{os.path.basename(path)}: bar {bar}, {voiced:.0%} voiced, {cents:.0f} cents off, {off:.0%} far off{note}", flush=True)
                    sound = resample_poly(sf.read(path)[0], OUT_RATE, RATE)
                    # Every singer as loud as the next, and each phrase rises to its middle.
                    sound *= 0.07 / np.sqrt(np.mean(sound ** 2)) * level * 10.0 ** (rng.normal(0.0, 1.0) / 20.0)
                    sound *= 0.75 + 0.25 * np.sin(np.pi * np.linspace(0.0, 1.0, len(sound)) ** 0.85)
                    # What a microphone close by adds: rumble below the voice, and edge above it.
                    sound = sosfilt(butter(2, 60.0, "highpass", fs=OUT_RATE, output="sos"), sound)
                    sound = sosfilt(butter(1, 6500.0, "lowpass", fs=OUT_RATE, output="sos"), sound)
                    fade = OUT_RATE // 50
                    sound[-fade:] *= np.linspace(1.0, 0.0, fade)
                    at = round((start * BEAT - LEAD) * OUT_RATE)
                    if at < 0:
                        sound, at = sound[-at:].copy(), 0
                        sound[:fade] *= np.linspace(0.0, 1.0, fade)
                    sound = sound[:out.shape[1] - at]
                    out[0, at:at + len(sound)] += sound * np.cos(angle)
                    out[1, at:at + len(sound)] += sound * np.sin(angle)
        path = os.path.join(SAVED, "Music", FILES[kind])
        out += np.random.default_rng(3).triangular(-1.0, 0.0, 1.0, out.shape) / 32768.0
        sf.write(path, out.T.clip(-1.0, 1.0), OUT_RATE, subtype="PCM_16")
        print(f"{path}: peak {20 * np.log10(np.abs(out).max()):.1f} dBFS")


if __name__ == "__main__":
    main()
