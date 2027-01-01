# Binaural sound for headphones

*Headphones (binaural)*, among the sound settings, filters each sound that comes from a place as a head and ears would, so that on headphones a player hears whether it's behind, above or below them. It's off by default, as it sounds wrong on speakers. With it off, the engine pans sounds left and right, as it did before there was a choice.

## What it covers

- **Everything from a place:** footsteps, reloads, shots, impacts, grenades, rockets, vents, death cries, nearby voices, and the ambience that [comes from places](ambience.md).
- **Not:** music, the announcer, the menus, the stereo beds and a player's own sounds. Those play in 2D, except a player's own footsteps, which are panned with a copy of the attenuation (`UShotAudioSubsystem::GetPanned`).
- **Mono or stereo.** The rifle's shots are in stereo, and both sides come from the same place. Until 2027-01-01 the plugin took mono only, so others' shots were panned.
- **Walls, distance and reverb work as without it.** The engine fades and muffles a sound before the filter, and mixes it and sends it to the map's reverb after.

## How it works

- `Plugins/BinauralAudio` is our own, small: an `IAudioSpatialization` that puts each sound through the HRTF of Valve's Steam Audio SDK 4.8.1, in `Source/ThirdParty/SteamAudio`. Its name is the `SpatializationPlugin` in `DefaultEngine.ini`. Its module is for clients only, and the plugin isn't in the dedicated server.
- **The sounds ask for it, and the setting overrules them.** `scripts/editor/set_binaural.py` sets it on all the attenuations; run it after making a new one. `SweepSnipe::Voice::MakeAttenuation` does it for voices. `UPlayerSettings::ApplyBinaural` sets `au.DisableBinauralSpatialization`, which the engine reads for each sound.
- **The engine's other switch, `au.EnableBinauralAudioForAllSpatialSounds`, would need no change to the attenuations,** but it takes in the player's own footsteps too, with no way to leave them out.
- **A sound can't change as it plays.** What plays for long starts again when the setting changes: the ambience's loops, voices and a rocket's motor. Turned off, a short sound that was playing falls silent until it ends. Turned on, it stays panned.
- **Without the plugin,** or if its library doesn't load, the setting isn't in the menu and sounds are panned. That's every platform but Windows.

## Loudness

`uv run --script scripts/audio/check_binaural.py` puts the footsteps through the same library from all round the listener, and compares them with the maps' beds, each ear by itself. It fails if the faintest step is harder to hear than panned. In dB above the bed, in the better ear and the octave where it's plainest, for a step 18 m off:

| | Panned, faintest | Binaural, faintest | Panned, on average | Binaural, on average |
|---|---|---|---|---|
| Drydock | 9.5 | 9.5 | 12.7 | 14.9 |
| Farfield | 5.5 | 9.4 | 8.8 | 10.5 |
| Ropeway | 4.8 | 8.5 | 8.0 | 11.1 |
| Spillway | 9.8 | 11.1 | 13.0 | 15.5 |

- **The faintest is straight ahead and below.** That's 2.4 dB worse on Drydock with the two equally loud on average, so binaural sound is 2.2 dB louder (`Gain` in `BinauralSpatialization.cpp`, and in the script).
- **These are lower than the 10 dB of [ambience.md](ambience.md#rules),** panned as well. `make_ambience.py` compares a step at its full level with the bed, but the engine's panning halves a sound straight ahead in each ear (6 dB). That was so before there was binaural sound.
- **No sound gets louder than 0.95 of full scale.** The filter can double the peak of an explosion close by, so the plugin turns that sound down for as long as it lasts.

## Cost

| On Spillway, replayed for 25 s | Sounds at once | The filter, over all threads | Mixing 21 ms of sound: average | 1 in 100 takes |
|---|---|---|---|---|
| A duel, binaural | 9 | 1.7% of one core | 0.30 ms (0.22 panned) | |
| Eight bots, panned | 18, at most 30 | | 0.30 ms | 0.7 ms |
| Eight bots, binaural | 19, at most 34 | 4.4% of one core | 0.49 ms | 2.8 ms |

Frame times are the same with and without. Starting the library takes 15 ms, once, as the game starts.

It adds 5 to 6 ms to when a sound is heard: the library looks 256 samples ahead to blend from one direction to the next. `scripts/benchmark.ps1 -Sound`, with and without `-Binaural`, measures the processor's part.

## Listening test

Only ears can judge this. On headphones, with Windows' own spatial sound off (*Settings > System > Sound*), play each with the option off and then on. It can be changed in the pause menu. `scripts/launch.ps1 -Duel -Map Ropeway -Bots 1 -PeacefulBots` gives you a bot that walks about and never attacks; fire a shot to call it over. Close your eyes for the answers.

1. **Ropeway, front or back.** Stand on the terrace with the other about 10 m off. Turn until the steps are in the middle, then say whether they're ahead or behind. Ten times, off and on.
2. **Ropeway, above or below.** Stand at the edge of the terrace while the other walks on the ledge, 5 m below, then change places.
3. **Spillway, above or below.** Stand on a walkway and listen to someone on the valve platform, 7 m higher, then change places. In the gallery, listen for someone on the tower's roof overhead.
4. **Spillway, front or back.** Near a vent, with the falls sounding: turn slowly all the way round. The vent should go round you smoothly, with no clicks.
5. **Anywhere.** Are steps as easy to hear as before? Do others' shots sound too bright, or too loud? Do your own steps and shots sound the same as with it off?

Off, 1 to 3 should be guesses.

## Open questions

- **More ears.** The listening test was done once, by one person, on Ropeway and Spillway (2026-12-31): both sounded good. Drydock and Farfield haven't been listened to, nor have other players' voices.
- **Whose ears.** The library's default is one person's (from the CIPIC database), and how well it works differs from person to person. It measured nothing lower than 45° below, so straight down sounds like that. The plugin could load another head from a SOFA file.

## Licences

The SDK is under the Apache License 2.0. Its `LICENSE.md` and `THIRDPARTY.md` are packaged with the game, as they ask.
