# Teams

A match is between two teams, *Red* and *Blue*, of one to four players each. They needn't be as large as each other, and any player can be a [bot](bots.md): two people and two bots can play four people. One against one is a duel, and [matchmaking](matchmaking.md) only makes those.

## Rules

- **The first team to the kills to win has won.** The host picks the number in the lobby. Unless they do, it's 5 for each player of the larger team (`DuelKillsToWin`), so 5 in a duel and 20 in 4v4, up to 50.
- **Teammates can be hurt,** by everything that hurts opponents. Killing one costs the team a point, also below zero, and everyone is told. It's no kill for the player, and nobody gets an assist for it.
- **A match goes on when someone leaves,** as long as both teams have somebody. When a team has nobody left, the other has won.
- **Whoever joins during a match plays at once,** on the smaller team, from a respawn point. If both teams are full, a bot makes way. With eight people the match is full.
- **Someone who comes back** during the same match gets their team and their record back, if there's still room. On the score screen they start from nothing.

## Picking a team

In the [lobby](match-service.md#the-lobby), the teams are listed one above the other. Just left of them is a column for what's open: the host's *Match options* to begin with, or the player's own *Settings* or the friends to invite.

- **Newcomers go to the smaller team,** counting its bots. Everyone can change to the other while it has fewer than four people. Whoever changes has to get ready again.
- **The host sets bots for each team,** how well they play, and the kills to win. Everyone has to get ready again for that.
- **The match starts** once everyone is ready and both teams have somebody.

## Telling them apart

Red wears red armor and Blue blue, both with bone markings, and their corpses and the arms you see in front of you do too. Red is red and Blue is blue for everyone, also in the lobby, scores and replays (`HudStyle::TeamColor`). Your own row is the lighter one, and your team's score has an arrow. Living teammates have their name and a mark over their head, also behind walls. Scoped, it's only the mark. The crosshair turns green on a teammate and red on an opponent, whatever your team.

## How it works

- `FDuelRules` counts by team. `ASweepSnipeDuelGameMode` runs every match, whatever its size.
- **Team and slot are different things.** The team is 0 or 1 (`GetTeam`). The slot (`GetDuelSlot`) is a number nobody else in the match has, for [replays](replays.md) and [results](player-stats.md). It isn't given to anyone else in the same match after its player leaves.
- **The armor's colors** are `TeamColors` in the game settings, put over the one soldier's materials by each client once it knows a player's team (`ASweepSnipeCharacter::UpdateTeamColors`). The two are about equally bright, so neither team is easier to see. Whoever has no team, like the dummies, wears the model's own bone and rust. The soldiers behind the main menu fight red against blue, and swap sides from scene to scene.
- **Replays from before there were teams** only have the slot, which was the team as well. `GetTeam`, `GetTeamScore` and the property `WinnerSlot` see to it that they still play.
- **Each map has one starting point per team,** tagged `Slot0` and `Slot1`. Teammates start beside the first (`FindSpotBesideStart`).

## Weak spots

- **The maps were made for duels.** They have 22 to 24 respawn points, and [spawning](spawning.md#team-games) recommends 40 to 60 for 4v4. The kills to win are guesses, to tune by play.
- **Someone may join only to kill teammates.** The host can't remove players.
- **Voice is by distance,** so opponents hear it too, and there's no channel for a team.
- **The announcer** has no line for the start of a team match. A duel has one.
