# MetaSounds

A MetaSound is a sound that the engine makes while it plays, from a graph of nodes, so it can be a little different each time. Footsteps are the first: everyone used to cycle through six recorded ones, and now no two are the same.

## Made by scripts

Graphs are binary, and [agents can't read those](../../CLAUDE.md), so **each MetaSound is made by a script, never by hand in the editor.** The script is the source, and the asset its output.

- `scripts/create-metasounds.ps1` makes them all, in about 20 s each. Close the editor first. It deletes each one's file before it starts the editor: the engine can't build over a MetaSound, and loads them all as it starts.
- `scripts/editor/metasound_tools.py` turns the engine's own builder (`UMetaSoundBuilderSubsystem`) into something that reads like arithmetic. It needs no plugin but Metasound itself.
- **To add one:** write its script after `create_footstep.py`, add it to `$Sounds` in `create-metasounds.ps1`, and point the setting for that sound at it. Give it a new attenuation only if none fits, and then run `set_occlusion.py`, `set_reverb_sends.py` and [`set_binaural.py`](binaural-audio.md).
- **Defaults surprise:** the noise node makes pink noise unless told otherwise, and a node's version isn't always 1.

## In the game

- `UShotAudioSubsystem` has 16 of each ready when a map starts. Otherwise the engine only begins to build one when it's played, and it's late. They go back and are used again, with new random numbers. In a replayed match of eight bots, all 414 steps heard came from there.
- Everything after that is as for a recording: distance, walls, reverb and [binaural sound](binaural-audio.md).
- **Cost:** about 0.4% of one core in that match, more than the recordings took. Frame times are the same. A step takes 0.4 ms to build and make.

## Footsteps

`MS_Footstep` is made as the recorded ones were: a thump that drops in pitch, and grit in three bands of noise. The pitch, the drop, how fast it fades, how loud each band is and the noise itself are new for each step.

- **They must always be heard,** as [ambience.md](ambience.md#rules) asks. So how loud they are is kept within about 1 dB either way. The test `SweepSnipe.Audio.Footsteps` plays 48 without a sound device, checks that, and leaves them in `Saved/Footsteps`.
- `uv run --script scripts/audio/check_footsteps.py` then compares those with the recorded ones and the maps' beds. On every map, even the faintest keeps the rule, and nine in ten stand out as much as the faintest recorded one did.
- **By ear,** they sounded good on Ropeway, beside the recorded ones (2027-01-01, one person).
- **The recorded ones,** `S_Footstep1` to `6`, are still there: the checks of the ambience, the match's music and binaural sound use them, and they're as loud. To hear them again, list them in `FootstepSounds`.

## Open questions

- **What's next:** shots and ricochets, which were recorded and mixed with care, so layers that vary over those rather than sounds made from nothing.
