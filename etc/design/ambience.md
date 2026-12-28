# Ambience

What a map sounds like when nobody does anything. Matches were silent between shots; there's still no music in them, only in the main menu and the lobby.

## Rules

- **It never hides a player.** Footsteps and reloads give people away, so the ambience is made to stay under them: a footstep 18 m off is at least 10 dB above it in the octave where the step is plainest, and 6 dB without counting its thump, which small speakers don't play. That's measured whenever the sounds are made. Occasional sounds aren't in that measurement, so they're quiet and rare, and none is like a step, a reload or a shot.
- **It tells nobody anything.** Nothing in it depends on what players do or where they are. Each client plays its own, at its own moments.
- **Both ends sound the same.** The maps match themselves turned half round, and so do the sounds that never stop.
- **It plays from the countdown until the lobby,** where the menu's music takes over. The fight behind the main menu has none.
- **Players set its volume** with *Ambience* in the settings, down to off.

## What there is

| | Drydock | Farfield |
|---|---|---|
| Everywhere (stereo) | The air of a large hall, wind on its roof, plant behind the wall | Wind over the valley |
| From places, always | Water in the slip, the workshops' lamps | Larches, the wind across the great dish, hum in the stations and galleries |
| Now and then | Drips in the slip, the crane's chain, the hull creaking | The dish and big antennas groaning, wires singing on the small masts |

The levels are initial values, to tune by play.

## How it works

- `FPlayableMap` in `USweepSnipeSettings` says what each map has: `AmbienceBed`, and `Ambience`, a list of sounds with their places, volume and waits. A new map needs those and its sounds. `USweepSnipeSettings::AmbienceVolume` is over all of it.
- `UAmbienceSubsystem` (`Effects/`) plays it, on clients only. `-LogCmds="LogSweepSnipeAmbience Verbose"` logs each occasional sound and where it came from.
- `scripts/audio/make_ambience.py` synthesizes the sounds and checks them against the footsteps; `scripts/editor/import_ambience.py` then imports them. Sounds that never stop fade out by 28 m (`SA_AmbienceNear`), occasional ones by 86 m (`SA_AmbienceFar`).
- They have the lowest priority, so they're the first to go when too many sounds play at once.

## Open questions

- **Open microphones.** Voice chat sends when it hears something. Ambience from someone's speakers could set it off; not tried yet.
- **Walls don't muffle it,** nor any other sound.

## Music in matches

Left out for now. If matches still feel empty, start with short cues for what everyone knows anyway: the countdown, match point, and the result. Music that follows the fighting would hide footsteps, and most fights are over before it could react.
