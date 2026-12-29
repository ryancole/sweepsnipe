# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "scipy"]
# ///
"""Has Qwen3-TTS make up voices for the monks who sing the menu's chant, for make_chant.py.

    uv run --script scripts/audio/make_chant_voices.py <folder>

Needs the voice design server: see etc/design/announcer.md. Each voice says TEXT, which make_chant.py relies on. The ones in use
are in etc/audio/ChantVoices. Describe only invented voices, never a real person's.
"""
import os
import sys

from make_announcer_samples import design, write

TEXT = "Oh, holy morning. We are all alone, and now we go home."
MANNER = " Smooth, sustained and resonant, with long open vowels, as if intoning a prayer in a stone chapel. Calm, solemn, steady level pitch, no drama. Clean close studio recording, no echo."
VOICES = {
    "tenor1": "A man in his thirties with a clear, light tenor voice, pure and gentle.",
    "tenor2": "A man in his forties with a warm, rounded tenor voice, soft at the edges.",
    "tenor4": "A man in his fifties with a high baritone voice, slightly reedy and earnest.",
    "bass1": "A man in his sixties with a deep, dark bass voice, broad and soft.",
    "bass3": "A man in his forties with a full bass-baritone voice, smooth and calm.",
    "bass4": "An old man in his seventies with a low, slightly weathered voice, humble and quiet.",
}
TAKES = (1, 2)


def main():
    folder = os.path.abspath(sys.argv[1])
    os.makedirs(folder, exist_ok=True)
    for name, voice in VOICES.items():
        for take in TAKES:
            write(os.path.join(folder, f"{name}_{take}.wav"), design(TEXT, voice + MANNER, take).clip(-1, 1))
            print(f"{name}_{take}", flush=True)


if __name__ == "__main__":
    main()
