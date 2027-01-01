# Ambience and music in matches

What a map sounds like when nobody does anything. The menu's music plays only in the main menu and the lobby; matches have the short cues at the end of this page.

## Rules

- **It never hides a player.** Footsteps and reloads give people away, so the ambience is made to stay under them: a footstep 18 m off is at least 10 dB above it in the octave where the step is plainest, and 6 dB without counting its thump, which small speakers don't play. That's measured whenever the sounds are made. Occasional sounds aren't in that measurement, so they're quiet and rare, and none is like a step, a reload or a shot.
- **It tells nobody anything.** Nothing in it depends on what players do or where they are. Each client plays its own, at its own moments.
- **Both ends sound the same.** The maps match themselves turned half round, and so do the sounds that never stop.
- **It plays from the countdown until the lobby,** where the menu's music takes over. The fight behind the main menu has none.
- **Players set its volume** with *Ambience* in the settings, down to off.

## What there is

| | Drydock | Farfield | Ropeway | Spillway |
|---|---|---|---|---|
| Everywhere (stereo) | The air of a large hall, wind on its roof, plant behind the wall | Wind over the valley | Thin, high wind | Wind in a gorge and the low roar of the drains |
| From places, always | Water in the slip, the workshops' lamps | Larches, the wind across the great dish, hum in the stations and galleries | The rope over the towers' rollers, the engines in the winding houses | Water going down each drain, pressure under the vents |
| Now and then | Drips in the slip, the crane's chain, the hull creaking | The dish and big antennas groaning, wires singing on the small masts | The towers groaning, the ropes singing | The gates and the tower groaning |

The levels are initial values, to tune by play.

## How it works

- `FPlayableMap` in `USweepSnipeSettings` says what each map has: `AmbienceBed`, and `Ambience`, a list of sounds with their places, volume and waits. A new map needs those and its sounds. `USweepSnipeSettings::AmbienceVolume` is over all of it.
- `UAmbienceSubsystem` (`Effects/`) plays it, on clients only. `-LogCmds="LogSweepSnipeAmbience Verbose"` logs each occasional sound and where it came from.
- `scripts/audio/make_ambience.py` synthesizes the sounds and checks them against the footsteps; `scripts/editor/import_ambience.py` then imports them. Sounds that never stop fade out by 28 m (`SA_AmbienceNear`), occasional ones by 86 m (`SA_AmbienceFar`).
- They have the lowest priority, so they're the first to go when too many sounds play at once.

## Open questions

- **Open microphones.** Voice chat sends when it hears something. Ambience from someone's speakers could set it off; not tried yet.
- **How much walls should muffle.** The levels [below](#walls) have been played on Drydock and sound good there; the other maps haven't.
- **Whether the [reverbs](#reverb) sound right.** Drydock's has been played and sounds good; the others are measured, but initial values, to tune by play.
- **Rooms.** A map has one reverb everywhere, so Farfield's control rooms and Ropeway's winding houses sound like the open air outside them. The engine can change it by volume (`AAudioVolume`).

## Walls

Walls muffle every sound that comes from a place: ambience, shots, footsteps, voices. They don't touch what plays in 2D: the beds, music, the announcer and a player's own gun.

- **The engine does it** (occlusion, on each `SoundAttenuation`): ten times a second it draws a line from the sound to the listener. If the world is in the way, the sound goes through a 1500 Hz low-pass at 0.7 of its volume, changing over 0.15 s. Players, corpses and things lying about don't muffle anything.
- **It's all or nothing.** The engine draws one line, so a thin post muffles as much as a hall, and sound doesn't come round corners.
- **Footsteps behind a wall are harder to hear, on purpose, but not gone.** Calculated from the sounds, one 12 m off is still 8 to 13 dB above the maps' beds in its plainest octave, and one 18 m off 4 to 9 dB. The rule at the top of this page is for steps with nothing in between.
- **Footsteps come from the height of the eyes,** for everyone but the player themself. From the feet, a crate that someone looks over would hide their steps.
- **Sounds made on a surface are moved 10 cm off it** (`ShotAudio::ClearOfSurface`), or the line could start inside the wall a bullet hit.
- **A new map's sounds must be in the open,** not inside a mesh, or they're always muffled.
- `scripts/editor/set_occlusion.py` sets it on all the attenuations; run it after making a new one. `SweepSnipe::Voice::MakeAttenuation` has the same numbers for voices, and the test `SweepSnipe.Audio.Walls` checks that they agree.
- [Binaural sound](binaural-audio.md), for headphones, needs a script run on new attenuations too.
- `au.DisableOcclusion 1` in the console turns it off, to compare.

## Reverb

Each map answers sounds like the place it is, with the engine's built-in reverb.

| | Rings on for | First echo after | |
|---|---|---|---|
| Drydock | 3.5 s | 30 ms | A great steel hall: the strongest and brightest |
| Spillway | 3.4 s | 120 ms | A gorge of rock and concrete |
| Farfield | 2.3 s | 220 ms | Hills, far off and soft |
| Ropeway | 1.6 s | 280 ms | Next to nothing to come back from |

- **Shots get the most of it,** a player's own too. Impacts get half as much, casings less, footsteps and voices little, so that it's plain where they come from. The ambience gets none: it was made with its place's sound in it. Music, the announcer and the other 2D sounds get none either.
- **It hardly hides footsteps.** A player's own shot hides a step 18 m off for 2.2 s even without reverb (until the step is 10 dB clear in some octave). On Drydock the reverb makes that up to 0.3 s longer, on Spillway about 0.1 s, and on the other two no longer. Measured by recording the engine's reverb submix; do that again before making one stronger.
- **What's behind a wall is muffled in the reverb too.**
- `FPlayableMap::Reverb` in `USweepSnipeSettings` is what it's like, and a new map needs one. `UReverbSubsystem` (`Effects/`) turns it on, on clients only. The engine's `DecayTime` isn't in seconds, whatever its tooltip says; the times above are measured.
- `scripts/editor/set_reverb_sends.py` sets how much of each kind of sound goes to it, on the attenuations and `SCL_Gunfire`. Run it after making a new attenuation. The test `SweepSnipe.Audio.Reverb` checks the result.

## Music in matches

Four short cues, at moments everyone knows about anyway. Each plays once in a match, on each client for itself. *Music* in the settings is their volume and the menu's.

| Cue | When | |
|---|---|---|
| Countdown | The last 3 s before play | A drum on each second and the strings climbing; its last beat is the start of play |
| Match point | The first time a team needs only one more kill. Not in a match to 1 | Quiet, and it doesn't resolve |
| Victory | The result, for the winner | The leap that opens the menu's chant, and home, in major |
| Defeat | The result, for the loser | The same leap, low voices only, left open |

- **They get out of the way.** Match point comes with a kill, so whoever died is away for 5 s: a footstep stands out of the cue as it does from the ambience from 4.5 s on. The countdown's is clear 2.5 s after play starts, with the players at opposite ends. `cut_match_cues.py` checks both.
- **No music follows the fighting.** It would hide footsteps, and most fights are over before it could react.
- They're made in monody, one after another in `etc/audio/MatchCues.monody.json`, which began as a copy of the menu's project: the same instruments, hall and 56 bpm. Render it, then run `scripts/audio/cut_match_cues.py` and `scripts/editor/import_match_cues.py`.
- **The announcer speaks as two of them fade:** the game mode once the countdown's has died away, and match point. See [announcer.md](announcer.md).
- `UMatchMusicSubsystem` (`Game/`) plays them; `FMatchCues` is the part that decides when.
- **In a [replay](replays.md#the-viewer)** they come at the same moments. After a jump in time, only a cue whose moment is still to come.
