# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "scipy"]
# ///
"""Cuts monody's render of the match cues into one file each, for scripts/editor/import_match_cues.py.

    uv run --script scripts/audio/cut_match_cues.py <render.wav> [folder]

The cues are made in monody (a DAW), at 56 bpm, one after another in one project: etc/audio/MatchCues.monody.json, exported
from monody with its audio inside; export it again after changing it. Without a folder this writes src/SweepSnipe/Saved/Music.

Two of them are heard while people play, so it checks that they're out of the way in time: from then on a footstep has to
stand out of them as it does from the ambience (make_ambience.py).
"""
import glob
import os
import sys

import numpy as np
from scipy.io import wavfile

from make_ambience import FAR_STEP, MARGIN, MARGIN_ABOVE_THUMP, OCTAVES, STEP_GAIN, db, loudness

BEAT = 60.0 / 56.0

# Name: (beat it starts at, seconds before it fades, seconds of fade, RMS of its loudest second, seconds until footsteps count).
CUES = {
    # Play begins 3 s in, with the players at opposite ends: it takes longer than this to get near anyone.
    "S_CueCountdown": (0, 3.4, 3.6, -21.0, 5.5),
    # It comes with a kill, so whoever died is away for RespawnSeconds: 5.
    "S_CueMatchPoint": (20, 2.6, 2.6, -27.0, 4.5),
    "S_CueVictory": (40, 8.0, 5.0, -18.0, None),
    "S_CueDefeat": (64, 8.0, 5.0, -21.0, None),
}


def main():
    saved = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "src", "SweepSnipe", "Saved")
    folder = os.path.abspath(sys.argv[2]) if len(sys.argv) > 2 else os.path.join(saved, "Music")
    os.makedirs(folder, exist_ok=True)
    rate, render = wavfile.read(sys.argv[1])
    if render.dtype != np.float32 or render.ndim != 2:
        raise SystemExit("Expected monody's render: 32-bit float, stereo")
    steps = []
    for path in sorted(glob.glob(os.path.join(saved, "PlaceholderAudio", "S_Footstep*.wav"))):
        step_rate, step = wavfile.read(path)
        steps.append([db(loudness(step / 32768.0, step_rate, hz).max() * STEP_GAIN) for hz in OCTAVES])
    if not steps:
        raise SystemExit("Not checked against footsteps: run scripts/editor/create_placeholder_audio.py in the editor first")

    good = True
    dither = np.random.default_rng(3)
    for name, (beat, hold, fade, level, clear_by) in CUES.items():
        start = round(beat * BEAT * rate)
        cue = render[start:start + round((hold + fade) * rate)].astype(np.float64)
        t = np.arange(len(cue)) / rate
        cue *= (np.cos(np.pi / 2 * np.clip((t - hold) / fade, 0, 1)) ** 2)[:, None]
        second = max(np.sqrt(np.mean(cue[i:i + rate] ** 2)) for i in range(0, len(cue) - rate, rate // 4))
        cue *= 10 ** (level / 20) / second
        top = np.abs(cue).max()
        if top > 0.95:
            raise SystemExit(f"{name} clips: {db(top):.1f} dBFS")
        data = np.round(cue * 32767 + dither.triangular(-1, 0, 1, cue.shape))
        wavfile.write(os.path.join(folder, f"{name}.wav"), rate, np.clip(data, -32768, 32767).astype("<i2"))
        print(f"{name:16} {len(cue) / rate:4.1f} s, peak {db(top):.0f} dBFS, each second's RMS {[round(float(db(np.sqrt(np.mean(cue[i:i + rate] ** 2))))) for i in range(0, len(cue) - rate // 2, rate)]}")
        if clear_by is not None:
            block = int(clear_by / 0.04)
            rest = np.array([db(loudness(cue, rate, hz)[block:].max(initial=0.0)) for hz in OCTAVES])
            margins = np.array(steps) - rest
            whole, above = margins.max(axis=1).min(), margins[:, 1:].max(axis=1).min()
            enough = whole >= MARGIN and above >= MARGIN_ABOVE_THUMP
            good &= bool(enough)
            print(f"  from {clear_by:.0f} s a footstep {FAR_STEP:.0f} m off stands out by {whole:.0f} dB, {above:.0f} without its thump{'' if enough else '  TOO LITTLE'}")
    if not good:
        raise SystemExit("A cue hides footsteps: make it shorter or quieter")


if __name__ == "__main__":
    main()
