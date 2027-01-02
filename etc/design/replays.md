# Replays and clips

**Designed in December 2026. Everything here is built, but for what says otherwise. Not on Azure yet: see [trying it](#trying-it).** How players watch their past matches, moving around in them freely, and make clips of their best moments. What has been tried, and what it showed, is under [what was checked](#what-was-checked).

- **A replay is a recording of the game's data, not a video.** The engine's replay system records what the server replicates, and the game plays it back in the real map. So the viewer can look from anywhere.
- **A clip is a stretch of a replay,** with a camera. It's a few numbers, not a file.
- **A video is made from a clip,** on the player's own machine, for people without the game.

## What happens

1. The match's server starts recording when the countdown does, to a file on its own disk, if the match [can count](#whats-recorded).
2. When the result is final, it stops, and sends the result as it [does now](player-stats.md#reporting-a-result).
3. Once the result is stored, it asks the match service where to put the replay, gets a link that allows writing that one file, and uploads it to Azure Blob Storage.
4. *Past matches*, in the main menu's *Profile*, lists the player's matches. Choosing one downloads its replay with a link of the same kind, for reading, and opens it. Leaving the replay goes back to the list.
5. In the viewer, the player marks a start and an end, and saves that as a clip or exports it as a video.

Playing never depends on any of this. If recording or uploading fails, the match and its result are as they'd be without it.

## What's recorded

**Only matches that [count in the stats](player-stats.md#what-counts),** so between people with accounts. A replay belongs to a row in `Matches`. Those with a bot are never uploaded, but a developer can record one locally with `-RecordReplays`.

One file per match. The lobby isn't in it, nor a change of map. A match both players dropped out of is recorded too, but deleted when the server begins the next.

### What the engine doesn't record by itself

It records what clients other than the owner get, and multicasts. That leaves gaps:

| Missing | Why | Instead |
|---|---|---|
| Every tick | It records 8 frames a second by default (`demo.RecordHz`). A sweep is over in one [30 Hz tick](sweep-sniping.md#our-model-sweep-sniping-emerges-from-the-simulation-tick) | `demo.RecordHz` is 60. The server only has 30 ticks a second, but at 30 one in ten was missed, as they aren't evenly spaced |
| Where a player looks | The engine smooths the yaw when playing, and only updates the pitch while a client gets the pawn too | `FRecordedView`, each tick's eye and aim |
| The sweep of each shot | Others only get the bullet's path (`FShotCosmetic`) | `FRecordedShot`: both aims, and where the targets were for the shot |
| Ammo | Only the owner gets it | `COND_ReplayOrOwner` |
| Hit markers | They're client RPCs | From `Multicast_HitCue`, which says who shot |
| Announcements | The same | `FRecordedAnnouncement` for kills, on the player state. The game mode and match point follow from what's recorded anyway |
| Picking something up | The same | `PickedUpTime` on the grenades and the launcher. Counts don't tell: a grenade can be thrown in the same tick |
| When a reload began | Only that one is under way, which isn't enough for a jump into the middle of it | `ReloadRecordedTime` on the guns. Replays from before 2027 don't have it: there, a jump starts the reload over |
| Which kills to mark | Nobody gets that | [Kills](#highlights), as events in the replay |
| The match's clock | The engine's estimate of the server's time is wrong for a while after a jump | `ReplayStartServerTime` on the game state |

What only replays need has the condition `COND_ReplayOnly`, so players never get it.

Voices are left out on purpose. People don't expect their talk to be kept.

### Hits that look like misses

The server [judges a shot against where the shooter saw the target](sweep-sniping.md#hit-detection-from-the-hit-detection-handoffs), up to 300 ms ago. A replay shows where everyone was on the server. So with a slow connection, a clean headshot can look as if it went past the head, exactly when players look closest.

That's why a shot is recorded with the targets' positions as they were judged. When the sweep is shown, the viewer draws a ghost of the target there. Without that, replays would seem to prove that hit detection is broken.

## The viewer

| | |
|---|---|
| Cameras | Free; behind a player; through a player's eyes, with their gun, scope, HUD and sounds |
| Time | Play, pause, 1/8 to 4x speed, skip 5 s either way, go to the last or next kill, click or drag along the timeline |
| Clips | [Make, play, save](#clips) and [export](#video) them. The timeline shows the clip in orange |
| Timeline | Marks each kill in its killer's colour, [highlights](#highlights) taller. The pointer over one names it |
| Show sweeps | Draws what each shot swept, its path, and a ghost of the target with what was hit in red. Says how wide the sweep was. Off by default |
| HUD | Scores and clock; through a player's eyes also theirs. **H** hides everything |

*Show sweeps* is the part that is ours alone: it shows players why a shot hit, and teaches the mechanic. It's seen best from the side, as through the shooter's own eyes the area is edge-on.

- **It starts through the player's own eyes,** as the service says which of them they were.
- **Names and kills have the colour of their [team](teams.md),** red or blue. The player the camera is with is underlined.
- **The keys from 1 to 8** go to each player, team by team. With more than two, their buttons are at the top.
- **Every button has a key,** which it names (`ASweepSnipeReplayController::SetupInputComponent`). The pointer stays on screen for the timeline, so the free camera turns while the right button is held.
- **`SweepSnipe::IsFirstPerson`** is what makes the view through a player's eyes: whether what's on screen is what this pawn sees. In a match that's `IsLocalHuman`. Use it for anything only the player sees or hears, or replays won't have it. `IsLocalHuman` is for what they see or hear early because they pressed the key: a replay gets that from the server, like other players. The engine shows what's marked `SetOnlyOwnerSee` by itself, as the pawn is the view target.
- **The view is a tick late** (`FViewHistory`). It moves evenly between recorded views, which come 30 times a second, and so needs the next one.
- **Jumping in time** loads the engine's nearest checkpoint and runs on from there, without effects. Corpses, blood and bullet marks are cleared, as they'd be from another moment, so those from before are missing.
- **After a jump, a paused replay runs two frames** at a hundredth of the speed before it stops again. What arrives in a jump is only posed and placed when the world ticks: without this, players had the wrong gun in their hands, and a rocket just fired was drawn round the camera.
- **What arrives in a jump didn't just happen.** An `OnRep` that starts an animation or a clock must ask `ASweepSnipeReplayController::IsJumping`, as `UWeaponSlotsComponent` does, or everyone seems to change guns at once. `GetSecondsBefore` says how far along something recorded with its time is, as for a reload.
- **What each client simulates for itself,** such as casings, corpses and [dropped weapons](knocking.md), may land differently from in the match.
- **What only a player hears,** such as picking something up and what the [announcer](announcer.md) tells them about a kill, is heard through their eyes and with no other camera.
- **The match's [music](ambience.md#music-in-matches)** and what the announcer says with it are everyone's, so they're heard with every camera. Victory or defeat is that of the player the camera is, or was last, with.
- **Sound isn't stretched.** At another speed, music and announcer still start when they should, but take as long as ever. Faster than about 1.5x there's no time for the countdown's music, so it's left out with its line.
- **A jump in time is silent** (`ShotAudio`, `UMatchMusicSubsystem::HandleJump`): what's playing stops, and what had happened by then isn't heard. Only sounds that go on, such as a rocket's flight, and the countdown's music are joined part way in. Whatever is recorded for its sound needs the time it happened, for `ASweepSnipeReplayController::IsNow` to check.
- **The viewer's controller is in the recording.** The engine makes it on the server when recording starts, from the game mode's `ReplaySpectatorPlayerControllerClass`. So its class, `ASweepSnipeReplayController`, has to be in `SweepSnipe`, as the game doesn't have the [match's module](match-service.md). It has no player state: with one, the server took it for a third player and ended the match.
- **Leaving waits for the end of the frame.** Loading the menu while the replay's world ticks crashes the engine.

## Highlights

The server already knows what's special about a kill: `PickAnnouncement`, for the [announcer](announcer.md). It adds an event to the replay for every kill that counts (`Replay::FKill`), with the killer, victim, weapon and that announcement, also for the winning kill, which the announcer passes over.

They mark the timeline. *Highlight* (**G**) goes through the player's own best five kills as ready-made clips, from 5 s before to 3 s after, through their eyes (`Replay::SuggestClips`). Kills close together become one clip. *No scope*, *Long shot* and other rare ones count for more than a headshot, and that for more than other kills. The replay has the kills, not the database, so *Past matches* can't offer them before it's opened.

## Clips

A clip has a match, a start and end, a camera and who made it (`Replay::FClip`). It lasts from 1 to 60 s. Only its player sees it, under *Profile*, *Clips*, where choosing it shows *Watch* and *Delete this clip* under it.

| Key | |
|---|---|
| **G** | The next [highlight](#highlights) |
| **I**, **O** | The clip starts, or ends, here |
| **R** | The free camera is here at this moment. **Backspace** takes the nearest point away |
| **L** | Play the clip |
| **K** | Save it |
| **X** | [Make a video](#video) of it. **Esc** stops that |

- **The camera** is the one in use when the clip is played, saved or exported: a player's eyes, the view behind them, or the free camera's path. A path is up to 40 points, which the camera moves smoothly between (`SamplePath`). One point is a camera that stays put.
- **It has no title,** only what's in it, such as *No scope, Drydock*. Text that players write for others needs moderating. The service takes letters only, and the game knows what they mean (`FKill::LabelText`).
- **A clip keeps its replay** beyond the [usual 30 days](#how-long-theyre-kept).

### Video

*Make video* plays the clip and writes an MP4 (H.264 and AAC, 60 frames a second) to *Sweep Snipe* in the player's *Videos* folder. It has what's on screen, without the viewer's own bar, and what's heard. An 8 s clip at 1600 x 900 is about 14 MB.

- **It's as large as the game's window,** up to 1080 lines (`FVideoExport::FitSize`).
- **At another speed** it plays, and so records, that much faster or slower.
- **On the player's machine.** Doing it on ours would need servers with graphics cards, which cost far more than everything else here.
- **It plays in real time,** so a 20 s clip takes 20 s, and a machine that can't keep up leaves frames out. Rendering frame by frame would be smoother on slow machines, but the sound would have to be made separately.
- **The game runs at 60 frames a second meanwhile,** and is heard also when it isn't in front.
- **We write it with Windows' Media Foundation,** as the engine's own MP4 writer for Movie Render Queue does. The engine's `GameplayMediaEncoder` and `AVEncoder` have been deprecated since 5.4, and the `AVCodecs` plugins that replace them are experimental.
- **Uploading it is left to the player.** They have places for videos already, and we'd have to moderate ours.

## Updates break replays

A replay holds what the game replicated, not what it looked like. After an update that changes the replicated classes, a map or a weapon, an old one may not open, or worse, show something that didn't happen.

- **Replays have a version of our own,** a number in the code (`Replay::Version`), stored with each. The game only opens those with its own number. The others still show in *Past matches*, as *Other version*.
- **Raise it only when old replays would be wrong,** so that most updates don't cost players theirs.
- **A test plays an old match:** `SweepSnipe.Replay.OldOnesPlay` (`Tests/ReplayPlaybackTests.cpp`), with all the others. It's 76 s between two bots on Ropeway, in `Tests/Replays/v1.replay`. The test plays all of it, and compares the kills, shots, pickups and announcements, and every 5 s where both players were and looked, with `v1.txt`. Then it jumps back and looks again. When it fails and the change has to stay, raise the number and [record it anew](#recording-the-tests-match).
- **It won't notice a wall that has moved,** as it only sees what's in the recording: whoever changes a map has to think of it. Its match is from before reloads had their time, so that part of it only counts once it's recorded anew. Nor does it notice that new recordings lack something, or anything about pictures and sound.
- **Clips break with their replay.** Only videos last, so *Clips* shows those of an older version as *Other version*.

### Recording the test's match

After raising `Replay::Version`, with the code as it will be released:

1. `.\scripts\launch.ps1 -Duel -Map Ropeway -Bots 2 -Clients 0 -RecordReplays`, until the server's log says `Recorded`. Only bots, so that nobody's name is in the repository. For a short one, set `DuelKillsToWin` to 3 meanwhile.
2. Copy it from `Saved/Demos` to `Tests/Replays/v<version>.replay`, which Git LFS keeps, and delete the old one.
3. Run the test with `-WriteReplayTest`, which writes `v<version>.txt`. Compare its kills with the server's log.

## Storage

A new storage account, `sweepsnipest<suffix>` (cut to 24 characters), with one private container, `replays`. [Crash reports](crash-reports.md) have another, `crashes`. Nothing in it can be read without a link from the service.

- **Files never go through the service.** It's small, and takes requests of at most 4 KB. It hands out links to a single file (user delegation SAS), good for 10 minutes: to a match's server for writing, to a player for reading.
- **Servers get no rights in Azure,** [as now](azure-matches.md#azure-resources). Someone who took one over could upload rubbish for its own matches, and nothing else.
- **The service's identity** gets Storage Blob Data Contributor on that container, and Storage Blob Delegator on the account, to make links. The account takes no keys (`allowSharedKeyAccess: false`).

### How long they're kept

| | Kept |
|---|---|
| `recent/<match id>` | 30 days. The storage account deletes them itself (a lifecycle rule), and the service stops offering them (`Replays.Kept`): change both together |
| `kept/<match id>` | Until the last clip of it is deleted. Saving the first copies the file here (`ClipKeeper`) |

At most 50 clips per player, so that `kept` has a limit.

### Cost

A match takes about 260 KB a minute, so 0.5 MB for one of two minutes and 1.3 MB for one of five. At that, 10,000 matches a month are 13 GB, about $0.25 a month, and some cents for storing and reading them. The first 100 GB a month sent out of Azure are free, then $0.087 each (South Central US list prices, December 2026). The larger risk is the [database's free time](player-stats.md#where-it-runs), as *Past matches* reads it. The service remembers each player's list until their next match, as it does their stats.

## The service

| | Who | Does |
|---|---|---|
| `POST /matches/<code>/replays` | The match's server, signed as results are | Gives the link to upload to. 409 if the match isn't stored, 410 if it has a replay or ended more than 15 minutes ago |
| `POST /matches/<code>/replays/done` | The same | Checks that the file is there and at most 50 MB, or deletes it. Then adds a row to `Replays` |
| `GET /history` | A Steam ticket | The player's last 50 matches, and which have a replay |
| `GET /replays/<match id>` | A Steam ticket, and only someone who played in it, among their last 50 matches or their clips | Gives the link to download |
| `GET`, `POST /clips`, `DELETE /clips/<id>` | A Steam ticket, for their own | Each answers with the clips there are then. At most 60 changes an hour, as each wakes the database |

The first two take `{"match": "<id>", "version": 1}`. A server can name any match, not only its own, as `Matches` doesn't say which server a match was on. But match IDs are random, only that match's players can see one, and the 410 leaves a few seconds to use it in.

`GET /history` can name the opponent as the [leaderboard](player-stats.md#the-leaderboard) does (`SteamNames`), and never gives a Steam ID.

New tables, with a [migration](player-stats.md#changing-it) and the rights for them:

- **`Replays`**: match, replay version, size, when it was stored, whether it's kept for clips.
- **`Clips`**: ID, match, account, start and end in ms, camera, what's in it, when it was made. The ID is the game's, so saving twice does no harm.

## Privacy

- **Only the two players can open a replay,** as it shows all the other did.
- **The file holds names, but no Steam IDs.** The engine replicates an ID with each player, so `ASweepSnipePlayerState` keeps it out of replays (`COND_SkipReplay`). Do the same with anything else that names an account.
- **Deleting a player's data** deletes the replays of their matches (`recent/<match id>` and `kept/<match id>`, and the rows of `Clips` and `Replays`), and with them the opponent's clips of those. A name can't be taken out of a file afterwards. [A script does it](player-stats.md#deleting-a-players-data).
- **Players' machines keep** a replay they've watched for 7 days, in `Saved/Demos`. Then the next one they watch deletes it.
- **An exported video is out of our hands,** and shows the opponent's name. *Hide opponent's name* (**T**), on by default, shows *Opponent* instead.

## The pieces

**On the server** (`SweepSnipeMatch`)
- `Game/ReplayRecorder`: starts and stops the engine's recording (`UReplaySubsystem`) for `ASweepSnipeDuelGameMode`. It ends a recording on the next tick: the engine crashes if that's while a connection is being closed, as when a player leaves.
- `Online/ReplayUploader`: a queue in a game instance subsystem, as `ResultReporter` is, so it outlives the map. It waits for the result to be sent and the engine to finish the file. A server with a replay to send isn't empty yet. It tries for 3 minutes, then gives up. Either way it deletes the file. A Shipping server prints what became of it: `SWEEPSNIPE REPLAY sent`, `lost` or `refused`.

**In the game** (`SweepSnipe`)
- `Replay/ReplayDownloads`: gets a match's replay and plays it. One the engine can't read is deleted, so that trying again downloads it anew.
- `Replay/SweepSnipeReplayController`: cameras, time and keys. Built.
- `Replay/MatchReplay`: what's recorded, and the plain logic for playing it back, with unit tests. Built.
- `Replay/ReplayShot`: draws a sweep. Built. Its material, `M_ReplayShot`, is made by `scripts/editor/create_replay_material.py`. The engine's debug drawing isn't in Shipping builds.
- `Replay/VideoWriter`: writes an MP4, on a thread of its own. Its libraries are loaded when used, as Windows N doesn't have them.
- `Replay/VideoExport`: takes the pictures from the back buffer and the sound from the main submix.
- `UI/SReplayViewer`: the timeline and buttons. Built.
- `UI/MatchHistory`: what the rows of *Past matches* say (`SMainMenu`).
- `Online/StatsService`: asks the service for past matches and links, as for stats.

**In the match service:** `ReplayStore` (`IReplayStore`, and `BlobReplayStore` for Azure), and `History`. The setting is `Replays:AccountUrl`. Locally the same store uses Azurite, Microsoft's stand-in for the storage, which `run-service.ps1 -Stats` starts. Without storage there are no replays, and nothing else changes. Its tests with Azurite are skipped unless `SWEEPSNIPE_TEST_STORAGE` is a connection string to one.

The engine's local file streamer does for both ends: the server writes one file, and the game plays the one it downloaded. Its HTTP streamer sends a match in pieces while it's played, which only [watching live](ideas.md#spectating) needs.

## What was checked

On 29 December 2026, with duels between two *Hard* bots on Drydock, of about two minutes each. The server was the Shipping one, in a container limited to one processor of a developer's machine.

| Question | Result |
|---|---|
| What does recording cost the server? | Little. A tick took 0.7 ms on average with it (3 matches) and 0.65 ms without (2 matches), of the 33 ms there are. 99% took under 1.8 ms. The longest was 22 ms with it and 17 ms without. A match with views and sweeps recorded as well, later that day, took 1.2 ms, and 99% under 2.4 ms: how much of that is the recording wasn't measured |
| How big is a file? | 330 to 395 KB for 1:45 to 2:05, and with views and sweeps about 440 KB for 1:50 |
| Does a Shipping game play what a Shipping server recorded? | Yes, though the match's game mode isn't in the game |
| Does a flick survive? | Yes. The played aim was within 0.01° of the server's in 95% of ticks, also counting only those in which it turned more than 3°. A few were off by more, one by 26°. Why isn't known |
| Can one jump in time? | Yes, 95 s ahead and 80 s back, each in well under 0.1 s |

On the same day, storage: two clients on a local server, then on a Shipping one in a container, with the real service but for Steam, a local database and Azurite. When one left, the replay was in the storage within a second of the result, and *Past matches* played it. A missing file and a damaged one gave a message.

Then clips: a Shipping game wrote 8 s of 1920 x 1080 with all of its 481 frames, evenly, and sound. In another, a shot was heard within 0.03 s of being seen. That was on a developer's machine.

Then sounds: on replays of bot matches, what's heard through each player's eyes over a whole match, after jumps, paused and at half speed, by the log. In two exported videos, the announcer, both pickups and match point's music were found in the sound, where they should be.

Not checked:

- **Deleting a player's data on Azure:** see [there](player-stats.md#deleting-a-players-data).
- **Azure's storage.** Links are made another way there than for Azurite, which only a test with a made-up answer covers. Nor whether the service may copy a file from `recent` to `kept` there.
- **Real Steam accounts** in *Past matches*.
- **Two people playing.** The viewer was also tried on matches between a bot and a scripted stand-in for a person, on a client of its own on the same machine: their view plays back smoothly, and files are a third larger. Real mice and networks are still to come.
- **An Azure server,** whose processor is slower.
- **Making a video on a slow machine,** or with several screens.

To measure again, give a server `-MeasureTicks`: after each match it prints `SWEEPSNIPE TICKS`.

## Trying it

```powershell
.\scripts\launch.ps1 -Duel -Map Drydock -Bots 1 -RecordReplays
.\scripts\launch.ps1 -Replay latest
```

Bots are recorded too this way. A match is complete once everyone is back in the lobby. The files are in `src/SweepSnipe/Saved/Demos`, and `-Replay` also takes a name.

For *Past matches* on a developer's machine: `run-service.ps1 -Stats`, with a server image of the same code, and a duel between two Steam accounts.

## Building it

1. ~~The checks.~~ Done, but for those above.
2. ~~The viewer.~~ Done.
3. ~~Storage: the service, uploads, *Past matches*.~~ Done, but for deploying it. Players have replays from then on.
4. ~~Clips, suggested ones, and video.~~ Done.

Raise `Replay::Version` freely until step 3 is deployed. After that, it costs players their replays.

## To decide

| Question | Suggestion |
|---|---|
| Should matches against bots have replays? | Not at first: they have no row in `Matches`. With few players around, many matches are against bots, so perhaps later, kept only on the player's machine |
| May a player share a clip that opens in the game? | Not at first. Whoever gets it gets the whole replay, and the opponent hasn't agreed. Videos do for sharing |
| Is 30 days right? | Start there. It's one number, and storage is cheap |

## Not included

Watching live, a website for clips, editing several clips into one, replays as evidence against cheaters, and a replay of your death during the match. The last would show where the killer was, which the [death camera](spawning.md) never does.
