# Announcer

A voice that names what a player just did, such as a headshot, and the big moments of a match. The voice is a deep, austere baritone that Qwen3-TTS made up from a description.

## Rules

- **Only whoever did it hears it.** Not the victim, nor anyone else. The game mode and match point are everyone's, like their music.
- **One line per kill,** for the most special thing about it, and one at a time. Lines never queue: a more special one cuts the other off, any other is left out.
- **An ordinary kill has none:** a body shot, a grenade that wasn't stuck, a melee from the front.
- **Nor has the kill that wins the match.** The result's music starts there.
- **It waits 0.3 s** (`AnnouncerDelaySeconds`), to come out from under the shot or explosion it's about.
- **Players set its volume** with *Announcer* in the settings, down to off.

From the least special to the most:

| Announcement | When |
|---|---|
| `Stuck` | Your grenade sticks to someone, or they step on it. Not to yourself |
| `Headshot` | A rifle kill to the head |
| `RocketKill` | |
| `LongShot` | A rifle kill from 80 m or more, head or not. The maps are 112 and 174 m long |
| `NoScope` | A rifle kill, fired without looking through the scope |
| `Backstab` | A melee kill from behind |
| `StuckKill` | The grenade stuck to them kills them. Not someone standing by |
| `Streak` | Every third kill without dying |
| `Duel` | The game mode's name, 2 s into play, once the countdown's music has died away. A new mode needs its own |
| `MatchPoint` | 3.2 s into match point's music, as it fades. Over before the 4.5 s after which footsteps count |

There's no line for kills in quick succession: with one opponent, who is away for 5 s, there are none. The distance and the streak are initial values (`USweepSnipeMatchSettings`, category *Announcer*), to tune by play.

## How it works

- **Kills:** the server knows what a kill was, from its `FDeathBlow`. `ASweepSnipeGameMode::AnnounceKill` counts streaks and asks `PickAnnouncement` (`Game/AnnouncerRules`, pure logic), then tells the killer's controller with a client RPC. The controller, not the pawn, because the killer may be dead too. A new game mode that overrides `OnPlayerKilled` has to call `AnnounceKill`.
- **Sticking:** the thrower's own machine already hears of it, so `AStickyGrenade` tells the controller there.
- **The game mode and match point:** `UMatchMusicSubsystem` knows when their music starts, and has the line follow (`CountdownLineSeconds`, `MatchPointLineSeconds`), also with the music turned off.
- **In a [replay](replays.md#the-viewer)** whoever looks through a player's eyes hears what they were told. The server records kills' announcements for that (`ASweepSnipePlayerState::RecordAnnouncement`), a bot's too. The rest comes about as in the match.
- `FAnnouncer` (`Effects/`) picks a line, never the same twice in a row, and plays it 2D, for `ASweepSnipePlayerController::Announce` and the replay's viewer. The lines are in `USweepSnipeSettings::AnnouncerLines`.
- **The engine does the rest.** The lines share a sound concurrency, `SC_Announcer`, with room for one, and their priorities follow the table. Their sound class, `SCL_Announcer`, has a passive sound mix, `SMX_Announcer`, that turns two other classes down while a line plays: the match cues to half (match point always comes with a kill), and gunfire, `SCL_Gunfire`, to 0.4. Footsteps and reloads stay as they are, so it hides no player.

## Changing the lines

Name WAVs `S_Announcer<Announcement><take>.wav`, such as `S_AnnouncerHeadshot1.wav`. `scripts/audio/master_announcer.py <their folder>` makes them cut through the gunfire and puts them in `src/SweepSnipe/Saved/Announcer`; then run `scripts/editor/import_announcer.py` in the editor. There are two takes of each; for more, add them to `AnnouncerLines`. `scripts/audio/make_announcer_placeholders.py` makes stand-ins, a run of notes for each, for announcements without a line yet.

For the voice:

- **Short:** 0.4 to 1.2 s, with no silence before it. `Stuck` shortest of all, as its victim is still alive and may be heard.
- Dry. The script sees to the loudness: -6 LUFS in the loudest 300 ms, like the start of the rifle's report. It writes stereo, because the engine plays mono 2D sounds at half volume in each speaker, which made the first ones hard to hear.
- To hear one in the game: `ss.Announce Headshot` in the console. The log says which line played (`LogSweepSnipeAnnouncer`), and the server's what it picked.
- **Its own.** Not an imitation of Halo's announcer, nor its names for things.

### Generating a voice

Qwen3-TTS VoiceDesign (Apache 2.0) makes a voice from a description, on this machine's GPU, with vLLM's Docker image. Once, to make the container (12 GB, and 4.5 GB for the model):

```powershell
docker run -d --name qwen-tts --gpus all --ipc=host -p 127.0.0.1:8091:8091 -v qwen-tts-models:/root/.cache/huggingface vllm/vllm-omni:v0.34.0 vllm serve Qwen/Qwen3-TTS-12Hz-1.7B-VoiceDesign --omni --port 8091 --trust-remote-code
```

After that, `docker start qwen-tts` and `docker stop qwen-tts`: it holds 9 GB of the GPU's memory while it runs. It's ready when http://127.0.0.1:8091/health answers.

1. `scripts/audio/make_announcer_samples.py` has several voices say a few lines each, to choose from by ear. Each line designs the voice anew, so one description can sound like different people.
2. `scripts/audio/make_announcer_lines.py` then speaks every line in the voice of one recording, so they all come from the same speaker. That's the cloning model's job, `Qwen/Qwen3-TTS-12Hz-1.7B-Base`: the same command with that model and `--name qwen-tts-clone`. Only one of the two can run at a time, as they share the port.

The announcer's recording is `etc/audio/AnnouncerVoice.wav`, so new lines can be in the same voice: change `LINES` in the script and run it with that file.

Describe or clone only invented voices, never a real person's.

## Open questions

- **Steam wants AI-generated voices disclosed** in its content survey, going by press reports. The choir in the menu's music is one too (`scripts/audio/make_chant.py`). Check the form before a release.
- **Open microphones.** A line from someone's speakers could set off their voice chat, and the opponent would hear it. Not tried yet.
- **Is `Headshot` too much?** Most kills may be one.
