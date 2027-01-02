# Voice chat

Players hear each other by proximity, as in Halo 3: during a match a voice comes from the speaker's head and carries only so far, so an opponent nearby hears you too. The range and volume are config (`USweepSnipeSettings`, category *Voice*).

## Rules

- **During a match,** a voice is at full volume within 5 m and fades to nothing at 40 m. It has a direction, so talking gives you away. Walls [muffle it](ambience.md#walls), as they do every sound, and it can be [binaural](binaural-audio.md).
- **In the lobby, and once a match is over,** everyone hears everyone, at the same volume wherever they are.
- **The dead still talk and hear,** from their body, until they respawn, as far as the living do.
- **The microphone is open by default,** and sends when it hears speech. *Settings*, behind the cog at the top right of the main menu and in the menus of a match, changes that to push to talk (hold **V** unless they changed the key, in menus too) or *Off*, which closes the microphone and hears nobody. It's the player's own choice for every match, not a match setting: servers always support voice chat. It's kept in the player's `GameUserSettings.ini`. The microphone is never open outside a match or its lobby.
- **A speaker icon** shows who is talking: by name in the bottom left of the screen, and on their row in the lobby. It shows you too, while your voice goes out.
- **Bots** neither talk nor listen.

The numbers are initial values, to tune by play. There are no teams yet; when there are, Halo 3 also let teammates talk at any distance, over a team channel.

## How it works

It uses the engine's own voice chat: the voice interface of the *Null* online subsystem records and compresses (Opus), and voice packets travel over the game's connection. It needs no account or outside service, and works for players who joined by address. EOS Voice Chat, the engine's other option, needs Epic's servers and a login.

- `FVoiceChat` (`Online/VoiceChat`) is the local player's end: it opens and closes the microphone. The engine only processes voice during an online session, so it makes one that exists only on that machine. Without a microphone you can still hear others.
- **The server decides who hears whom.** It passes a packet on only to those in range (`ASweepSnipePlayerController::IsPlayerMuted`), so a modified client can't listen in from across the map. It never decodes the audio.
- **Nobody can speak as someone else.** The engine believes the speaker's id in a packet, which a modified client can change. Our net driver, `USweepSnipeNetDriver` (the `GameNetDriver` in `DefaultEngine.ini`), has the server drop packets whose id isn't that of the player whose connection they came over (`Voice::IsFrom`). A player's own game chooses that id when joining, so if two players have the same one, neither is heard. That can also happen to someone who rejoins before the server has noticed they were gone, for up to 30 s. `LogSweepSnipeNetDriver Verbose` logs what's dropped.
- `UPlayerVoiceComponent`, on each player state, is the engine's `UVOIPTalker`: it places the voice at the head and sets how it fades.
- **Voices are encrypted** on the way, [like the rest of the game's traffic](match-service.md#encryption).
- **It stops while the map changes** (`ASweepSnipePlayerController::PreClientTravel`) and starts again on the new one. The voice engine's playback belongs to the old map, and the game crashes if any of it is left when that goes.
- Speech is held back 0.15 s against late packets (`voice.JitterBufferDelay` in `DefaultEngine.ini`). How loud counts as speech is `voice.SilenceDetectionThreshold`, still the engine's default.

`-LogCmds="LogSweepSnipePlayerVoice Verbose"` logs who is heard, and from where. To test without speaking, `-ExecCmds="voice.SilenceDetectionThreshold 0,voice.MicNoiseGateThreshold 0"` sends all the time. Do that whenever players, worlds or travel change: much of this only runs while someone talks.

## Before it goes on the internet

- **One player can't be muted.** *Off* does that in a duel, but not with more players.
