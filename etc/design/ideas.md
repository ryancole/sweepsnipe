# Ideas for later

Nothing here is decided or built. When work on one starts, give it its own design doc and take it off this list.

## Game mode modifiers

Options the host turns on in the lobby to change how a match plays, on top of any game mode. Several can be on at once.

- **Low gravity:** higher, slower jumps, and grenades that fly further.
- **No scope only:** the rifle can't zoom.
- Others to consider: headshots only, no shields, melee only, no grenades or unlimited ones, one round per magazine, faster movement.

Worth knowing when starting:

- **Settings are global.** Tuning lives in `USweepSnipeSettings`, which is the same for every match. Modifiers belong to one match: the server should own them and replicate them on the game state, for clients to predict with. Changing the settings object would do neither.
- **Gravity is in two places.** Players, blood and corpses use the world's; grenades have their own (`GrenadeGravity`), which bots also aim their throws with. Bullets don't drop.
- **The lobby has part of the pattern:** the host's choice of map goes through `ASweepSnipePlayerController::Server_ChangeMap`. Modifiers would have to be kept across a map change, for example in the travel URL, as the number of bots is.
- **Bots must follow them too,** for example by not trying to scope.
- **Show them** in the lobby, so players know before they ready up.

## Spectating

Two ways, for different audiences. Start with the first.

- **A few invited spectators: the engine's own networking,** over UDP. They join the match's server as players do, and the match service only gives them a pass.
- **A larger audience: the engine's replay system over HTTP.** The server records the match once and uploads it in chunks, which viewers get from a separate service, some seconds behind. The number of viewers doesn't affect the match, and it could share the recording with [replays](replays.md). Check the state of the engine's HTTP replay streamer in 5.9 first.
- **For people without the game,** stream video on Twitch or YouTube.

Worth knowing when starting:

- **A duel refuses a third person** (`ASweepSnipeDuelGameMode::PreLogin`). Spectators need a kind of pass of their own and a limit, and mustn't take a slot or keep an otherwise empty server running.
- **Live spectators can tell a friend where the opponent is.** Allow only those the players invite, or add a delay.
- **Each one costs the match's server** processor time and traffic, and it has one vCPU. Measure how many it can take.
