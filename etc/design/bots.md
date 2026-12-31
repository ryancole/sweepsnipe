# Bots

A bot is a player whose decisions are made on the server. It has a player state, a slot and a score like anyone else, and it works the same character through the same calls a human's keys make: walk, turn the view, trigger, zoom, reload, change guns, grenade, melee. The rules, damage and hit detection don't know the difference, and neither do clients. All their code is in the server's module, `SweepSnipeMatch`; the game players get doesn't have it.

## Using them

The host gives each [team](teams.md) up to four, and picks how good they are, in the lobby. The match service starts its servers without any. In the [lobby](match-service.md#the-lobby) they're always ready.

- **Server:** `?Bots=1?BotDifficulty=Hard` after the map, or `scripts/launch.ps1 -Duel -Map Drydock -Bots 1 -BotDifficulty Hard`.
- **By team:** `3v4` in place of the number. A number is shared out to make the teams as even as can be with one human.
- **While playing,** where the match runs: `ss.Bots <count> [Easy|Normal|Hard]`. `LogSweepSnipeBot Verbose` logs what they see and shoot at.

## Rules

- **The number asked for is kept, as far as there's room.** Humans come first: one joining a full team takes a bot's place, and the match goes on. When a human leaves, a bot comes back.
- **Every mode has them.** `ASweepSnipeGameMode` adds and removes them. A new mode works with `GetPlayers()` and overrides `OnPlayerJoining`, `OnPlayerJoined`, `Logout`, `GetMaxPlayers` and, with teams, `GetNumTeams`; iterating player controllers would miss bots.
- **They only know what a player there could:** what's in their field of view (narrower when scoped) and not behind cover or grenade smoke, and gunfire, roughly where from.
- **They mind their teammates:** they don't shoot while one is in the way, nor send a rocket or grenade near one. Where teammates are, they always know, as people do from the marks over their heads.
- **No aim help.** They miss for the same reasons people do.

## How they shoot

They sweep. The aim settles beside the head, then drags across it at a steady rate with the trigger pressed on the way, so the shot's tick covers the target; [the simulation](sweep-sniping.md) does the rest. If only the body shows, they sweep that. `FBotSkill` holds what separates the difficulties, as config (`USweepSnipeMatchSettings`, category *Bots*): reaction time, time to line up, aim error, sweep speed, trigger timing, turning speed, tracking lag, use of grenades and how soon they [melee](melee.md) someone close. Angles shrink with zoom, as mouse movement does.

**Tracking lag** is what makes dodging work: a bot leads a target by where it was a moment ago and how it was moving, so changing direction throws it off.

Bot against bot in the Arena (a small walled map, since removed), a kill takes about 9 shots on easy, 3.5 on normal and 2 on hard. Normal has been played and feels right; easy and hard are initial values, to tune by play. Below 30 frames per second on the machine running the match, bots miss much more, because several simulation ticks then share a frame.

With a [rocket launcher](rocket-launcher.md#bots) they don't sweep: they lead the target and aim at its feet.

## How they move

They patrol toward other player starts, respawn points included, investigate the last sign of someone, strafe (sometimes crouching or jumping) in a fight, take cover while the shield is low, run from grenades, sidestep rockets, and pick up both grenades and launchers.

Maps hold no navigation data. The first bot has it built from the level's collision (`UBotNavigationSubsystem`), in about a second, so new maps need nothing. It covers walking and [vents](spillway.md#vents): bots don't plan jumps or drops, but if stuck they take a run at the obstacle and jump. The rim of Farfield's dish still stops them now and then.

A level with fewer player starts than players starts bots on open ground, 40 m or more from everyone.

## For code that plays sounds or draws for "the local player"

On the server `IsLocallyControlled()` is true of every bot. Use `SweepSnipe::IsLocalHuman()` for anything only the person at this machine should see or hear. Or `IsFirstPerson()`, which is also true of the player whose eyes a [replay](replays.md#the-viewer) is watched through, unless it's something they see or hear before the server knows of it.
