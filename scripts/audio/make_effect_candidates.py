# /// script
# requires-python = "==3.12.*"
# dependencies = ["moss-soundeffect-v2", "torch==2.9.0", "torchaudio==2.9.0", "torchvision==0.24.0", "soundfile"]
#
# [tool.uv.sources]
# moss-soundeffect-v2 = { git = "https://github.com/OpenMOSS/MOSS-TTS", subdirectory = "moss_soundeffect_v2", rev = "6d24d68d3cb785c9ce8b627e18e1ae83c162c7f0" }
# torch = { index = "pytorch" }
# torchaudio = { index = "pytorch" }
# torchvision = { index = "pytorch" }
#
# [[tool.uv.index]]
# name = "pytorch"
# url = "https://download.pytorch.org/whl/cu128"
# explicit = true
# ///
"""Has MOSS-SoundEffect make raw material for sound effects, to build them from in monody (cut_effects.py) or in mix_effects.py.

    uv run --script scripts/audio/make_effect_candidates.py <folder> [--count 16] [ShieldShatter ...]

MOSS-SoundEffect v2.0 (Apache 2.0) makes sounds from a description, on this machine's GPU. The first run downloads it: 11 GB,
kept in Hugging Face's cache. Writes <folder>/<layer>_<seed>.wav, 48 kHz, and skips those that are there already. With names,
it makes only those layers'.
"""
import argparse
import os
import time

# The model compiles itself for speed otherwise, which needs a C++ compiler on Windows.
os.environ.setdefault("TORCHDYNAMO_DISABLE", "1")

import soundfile
import torch
from moss_soundeffect_v2 import MossSoundEffectPipeline

MODEL = "OpenMOSS-Team/MOSS-SoundEffect-v2.0"

# By layer: seconds, and what to make.
LAYERS = {
    "ShieldShatter": (3, "A thin glass-like energy barrier shattering in one sharp burst, bright crystalline shards scattering, close up, dry studio recording."),
    "ShieldArc": (3, "A single powerful high-voltage electrical discharge, one sharp snap followed by brief crackling sparks, close up."),
    "ShieldCollapse": (3, "A science fiction force field collapsing, an energy burst and then an electric hum quickly powering down, falling in pitch."),
    "HeadCrack": (2, "A single bullet striking a hard armored helmet, one sharp loud crack, close up, dry studio recording, no echo."),
    "HeadMetal": (2, "A single hard hammer blow on a thick steel plate, one short bright metallic clank, close up, dry."),
    "HeadThump": (2, "A single heavy punch hitting a body, one deep short thud, close up, dry studio recording."),
    "BoltOpen": (2, "A bolt-action rifle bolt being lifted and pulled back sharply, one metallic click and slide, close up, dry studio recording."),
    "MagazineOut": (2, "A rifle magazine being released and pulled out of a gun, a click and a short metallic slide, close up, dry studio recording."),
    "MagazineIn": (2, "A loaded metal rifle magazine being pushed into a gun and locking with a solid clack, close up, dry studio recording."),
    "BoltClose": (2, "A rifle bolt being slammed forward and locked shut, one heavy metallic clack, close up, dry studio recording."),
    "GrenadeBlast": (4, "One powerful grenade explosion, a sharp crack and a deep boom, then a short rumbling tail, close up, outdoors."),
    "GrenadeDebris": (3, "Dirt, gravel and small metal fragments raining down onto the ground after an explosion, close up, no voices."),
    "GrenadeWhoosh": (2, "A small heavy object thrown past, one quick soft whoosh of air with a brief rustle of cloth, close up, dry studio recording."),
    "GrenadeClank": (2, "A small solid metal ball dropped once onto concrete, one short hard clank, close up, dry studio recording."),
    "GrenadeSplat": (2, "A heavy ball of sticky gel slapped onto a surface, one short wet squelching impact, close up, dry studio recording."),
    "GrenadeSizzle": (4, "A steady electric sizzle, hissing and crackling sparks from a burning energy fuse, close up, constant, dry."),
    "ImpactStone": (2, "A single high-powered rifle bullet hitting a concrete wall, one sharp hard crack with bits of stone chipping off, close up, dry, no gunshot."),
    "ImpactDirt": (2, "A single bullet hitting packed dirt and gravel, one short hard thud with a small spray of grit, close up, dry, no gunshot."),
    "ImpactMetal": (2, "A single bullet striking a thick steel plate, one short hard metallic smack, close up, dry, no gunshot."),
    "RicochetWhine": (3, "A single bullet ricocheting off rock and whining away into the distance, a sharp hit then a fluttering whistle falling in pitch, no gunshot."),
    "NearMissCrack": (2, "A supersonic bullet passing very close to the listener, one sharp dry crack like a whip and a short hiss of air, no gunshot."),
    "NearMissWhiz": (2, "A bullet whizzing past the ear, one very fast short whoosh of air from one side to the other, no gunshot."),
    "GrenadeClip": (2, "A small metal canister picked up and snapped into a belt clip, one short click and rattle, close up, dry studio recording."),
}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("folder")
    parser.add_argument("layers", nargs="*")
    parser.add_argument("--count", type=int, default=16)
    options = parser.parse_args()
    os.makedirs(options.folder, exist_ok=True)

    pipe = MossSoundEffectPipeline.from_pretrained(MODEL, torch_dtype=torch.bfloat16, device="cuda")
    for layer in options.layers or LAYERS:
        seconds, prompt = LAYERS[layer]
        started = time.time()
        for seed in range(options.count):
            path = os.path.join(options.folder, f"{layer}_{seed:02d}.wav")
            if os.path.exists(path):
                continue
            sound = pipe(prompt=prompt, seconds=seconds, num_inference_steps=100, cfg_scale=4.0, seed=seed, progress_bar_cmd=lambda steps: steps)
            soundfile.write(path, sound[0, 0].float().cpu().numpy(), pipe.sample_rate, subtype="FLOAT")
        print(f"{layer}: {time.time() - started:.0f} s", flush=True)


if __name__ == "__main__":
    main()
