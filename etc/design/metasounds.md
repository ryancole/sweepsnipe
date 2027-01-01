# MetaSounds

A MetaSound is a sound that the engine makes while it plays, from a graph of nodes, so it can be a little different each time. Footsteps are, and the rifle's shots and bolt, and bullets that hit, bounce or pass close. Before, each of those was one recording, or cycled through four or six.

## Made by scripts

Graphs are binary, and [agents can't read those](../../CLAUDE.md), so **each MetaSound is made by a script, never by hand in the editor.** The script is the source, and the asset its output.

- `scripts/create-metasounds.ps1` makes them all, in about 20 s each. Close the editor first. It deletes each one's file before it starts the editor: the engine can't build over a MetaSound, and loads them all as it starts.
- `scripts/editor/metasound_tools.py` turns the engine's own builder (`UMetaSoundBuilderSubsystem`) into something that reads like arithmetic. It needs no plugin but Metasound itself.
- **To add one:** write its script after `create_footstep.py`, add it to `$Sounds` in `create-metasounds.ps1`, and point the setting for that sound at it. Give it a new attenuation only if none fits, and then run `set_occlusion.py`, `set_reverb_sends.py` and [`set_binaural.py`](binaural-audio.md).
- **Defaults surprise:** the noise node makes pink noise unless told otherwise, and a node's version isn't always 1.

## In the game

- `UShotAudioSubsystem` has some of each ready when a map starts: 16 of each surface's steps and of the shots, 8 of the bolt, and 4 of each of the others. Otherwise the engine only begins to build one when it's played, and it's late. They go back and are used again, with new random numbers. In a replayed match of eight bots, all 466 heard came from there. It gets the recordings they play ready too (`ShotAudio::PrepareWaves`).
- Everything after that is as for a recording: distance, walls, reverb and [binaural sound](binaural-audio.md).
- **The engine keeps only 112 ready,** and with these twelve sounds that's how many there are. Its own number is 64: `DefaultEngine.ini` raises it. Past that it drops the oldest without a word, so the game logs a warning as a map starts (`LogSweepSnipeShotAudio`). To add a sound, lower the others' numbers in `ShotAudio.cpp`, or raise it in both places (`au.MetaSound.Experimental.OperatorPool.SetMaxNumOperators` and `MostReady`).
- **They start no later than a recording does.** Played through the whole mixer 14 times each, both begin in the same blocks of it, 21 ms apart.
- **Cost:** about 1.7% of one core in that match, more than the recordings took: 0.4% for steps, most of the rest for shots. Frame times are the same.

## Footsteps

A footstep is made as the recorded ones were: a thump that drops in pitch, and grit in three bands of noise. The pitch, the drop, how fast it fades, how loud each band is and the noise itself are new for each step.

- **They must always be heard,** as [ambience.md](ambience.md#rules) asks. So how loud they are is kept within about 1 dB either way. The test `SweepSnipe.Audio.Footsteps` plays 48 of each without a sound device, checks that, and leaves them in `Saved/Footsteps`.
- `uv run --script scripts/audio/check_footsteps.py` then compares those with the recorded ones and the maps' beds. On every map, even the faintest keeps the rule, and nine in ten stand out as much as the faintest recorded one did.
- **By ear,** they sounded good on Ropeway, beside the recorded ones (2027-01-01, one person).
- **The recorded ones,** `S_Footstep1` to `6`, are still there: the checks of the ambience, the match's music and binaural sound use them, and they're as loud. To hear them again, list them in `Footsteps`.

### By surface

Someone running over a steel deck sounds unlike someone on grass: each [surface](surfaces.md) has its own, made by `footstep_tools.py` with other numbers. All have the same thump.

| | On |
|---|---|
| `MS_Footstep` | Stone |
| `MS_FootstepMetal` | Metal: less grit, and three notes that ring |
| `MS_FootstepWood` | Wood: a hollow knock, and a short, sharp click |
| `MS_FootstepEarth` | Earth: it gives and rustles, and lasts longer |

**None may be easier to hear than another,** or where one walks would decide fights. `check_footsteps.py` allows 1.5 dB either way from stone, on each map's bed, in the open and behind a wall. They're within 0.8 dB. That holds because each octave is about as loud on every surface, so what differs is when it sounds, and whether it's a note or noise. Keep to that when changing one.

**By ear,** they sounded good in a match on Farfield (2027-01-01, one person). Wood wasn't walked on there.

## Shots and bullets

These were recorded and mixed with care, so they still play the recordings, and vary what can be varied without making it another gun.

- **A shot,** `MS_RifleReport`, picks one of the four recordings, never the same twice in a row, up to a third of a semitone higher or lower. It has more or less weight and bite each time, and a fresh crack on top that's over in a few hundredths of a second. It's in stereo, as a player's own is heard in both ears.
- **A ricochet,** `MS_Ricochet`, has one recording, so that varies more: two semitones, its weight and bite, and a faint whine that starts somewhere else each time, falls and flutters.
- **A bullet hitting stone,** `MS_WorldImpact`, picks one of four recordings, up to a semitone and a half higher or lower, and lets a little grit fall after it.
- **On [other surfaces](surfaces.md)** it's the same recordings with something taken away and something added: `MS_ImpactMetal` has less weight and three notes that ring, `MS_ImpactWood` no highs and a hollow knock, `MS_ImpactEarth` only its lows, a thump and soil that patters down.
- **A near miss,** `MS_NearMiss`, has one recording too: two semitones, its weight and bite, and the air that rushes in behind the bullet.
- **The bolt,** `MS_RifleCycle`, changes least, as it's one machine that a player hears after each of their shots: half a semitone, and its weight and bite. Nothing is added.
- **They must sound like the same rifle, and hide footsteps no longer.** The test `SweepSnipe.Audio.VariedShots` leaves 16 of each in `Saved/Shots`, and `uv run --script scripts/audio/check_shots.py` compares them with the recordings: a shot is within about 1.5 dB in every octave, and hides a step 18 m off for about 2.2 s, as the recorded ones do.
- **By ear,** all of them sounded good (2027-01-01, one person).
- To hear the recordings again, list `S_RifleReport1` to `4` in `FireSounds`, and `S_Ricochet` as `RicochetSound`. The others are `S_RifleCycle1` to `4` in `CycleSounds`, `S_WorldImpact1` to `4` in `BulletImpacts`, and `S_NearMiss` as `NearMissSound`.

## Open questions

- **In a packaged game,** only the footsteps have been tried. The others play recordings, which have to be packaged with them.
