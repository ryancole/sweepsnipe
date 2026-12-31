# Spawning

Where players come back after dying. It works like Halo 3's, as measured in play by Michael "FyreWulff" Kidder: [Halo 3 spawn system](https://halo.bungie.org/misc/fyrewulff_spawnsystem/) (2010). Every number is config (`USweepSnipeMatchSettings`, category *Spawning*; the respawn delay is `USweepSnipeSettings::RespawnSeconds`).

## Rules

- **Starting points and respawn points are separate.** A player first appears at a starting point: their team's end, for each new match. Someone who joins during play uses respawn points at once. After that they only use respawn points.
- **The heaviest respawn point wins,** equals at random. All start at **1000**, and each player and death near one changes that for whoever is about to respawn:

| Near the point | Weight | Full within | Nothing from |
|---|---|---|---|
| An opponent, now or in the last 7 s | -500 | 1 tile | 6 tiles |
| A teammate, now or in the last 7 s | +500 | 1 tile | 6 tiles |
| A death, your own or a teammate's | -700, less 100 for each second since | 2.5 tiles | 6 tiles |

- **Each player counts once per point,** by the nearest they've been. Deaths add up, so dying twice in one place puts you further off it.
- **A dead player's whereabouts stop counting;** only their death does. Your own whereabouts never count for you.
- **Walls and lines of sight don't matter.** Distances go straight through floors and walls, and you can respawn in someone's view.
- **Blocked points are out:** someone standing on one, or something solid in it. Grenades, pickups and corpses don't block.
- **If all are blocked,** any free starting point will do. If those are taken too, the player waits until something is free.
- **Respawning takes 5 s,** as in Halo 3. The weights are made for that: a death still counts 200 when its victim comes back.
- **Until then you see your own body,** as in Halo 3, and can look around it (`FDeathCamera`). The camera never shows your killer, not even after a match's last kill.
- Without teams everyone else is an opponent. In a duel each player is a team of one, so nothing ever draws you to a point; it only decides which are out.

## What's certain and what isn't

The writeup is measurements from outside, and says itself that the engine's values may differ. The 1000 is confirmed by Bungie; the rest of the numbers are its author's estimates. Where it leaves something open, this is what we chose:

- **How big a tile is.** Distances are in squares of the Sandbox map's grid, with no conversion given. We take **2 wu (6.1 m)**, so an opponent's effect ends at 36.6 m. This is a guess, and the first thing to tune by play.
- **How weight falls off with distance.** The writeup's text only says it depends on proximity. The table above is fitted to the numbers in its diagrams. The one diagram with an opponent near other points has them count for more at 5 to 6 tiles (300) than this does; we use the same curve as for teammates, as its table gives both the same distance.
- **Heaviest or weighted dice.** It uses the language of both. In its worked examples the heavier point always wins.
- **Your own whereabouts.** Its examples count your last position in favour of the point you died at until you respawn. That would mostly cancel the death, whose purpose is to send you elsewhere.

## Team games

Much of [the writeup](https://halo.bungie.org/misc/fyrewulff_spawnsystem/) is about teams. The teammate weight above follows `ASweepSnipePlayerState::GetTeam()`. Left out so far (weights are the author's estimates):

- **Respawn areas** mark which points belong to a team. In Team Slayer they add 300 to their team's points but don't enforce anything: a team can still get the other side's. In objective modes they are enforced. Standing in one changes nothing.
- **Areas can hurt small Slayer maps,** where they lead to spawn camping. The writeup advises leaving them out there.
- **Your own flag on its post** adds 700 to points within 3 to 3.5 tiles. Areas can also be active only while the flag is home, or only while it's away.
- **A captured territory** adds 300 to the points in it for the team that holds it.
- **Free-for-all** uses only the neutral area.
- **More points for more players** (minimum / best): 2v2 10 / 25, 3v3 25 / 40, 4v4 Slayer 40 / 55-60, 4v4 objective 50 / 70, 8v8 75-80 / 90-100. Our maps have 22 to 24, which is few for 4v4.
- **One starting point per team** is enough in Halo 3, whose other players then spawn around the first. Ours does the same: teammates start beside it, on the nearest free ground (`FindSpotBesideStart`).

## Maps

`scripts/editor/place_respawn_points.py` holds every map's respawn points and places them: 22 on Drydock, 24 on Farfield, 24 on Ropeway, 24 on Spillway, the same for both sides. Run it again after rebuilding a map. A point is a `PlayerStart` tagged `Respawn`; any other `PlayerStart` is a starting point. A map without respawn points uses its starting points.

From the writeup: many points (10 to 25 for the smallest games), spread evenly, facing the middle, not looking at a wall, not out in the open.

## How it works

- All of it is in the server's module, `SweepSnipeMatch`. `Game/SpawnWeights` is the pure part: where players have been and died, and what a point weighs for someone.
- `ASweepSnipeGameMode` notes where everyone alive is four times a second and picks the point in `ChoosePlayerStart`, so every mode gets this. A mode says with `IsStartFor` which starting points are whose, says with `MaySpawn` when nobody may appear (a duel's lobby and result), calls `StartOver` for a new match, and must call `RecordDeath` if it overrides `OnPlayerKilled`.
- `LogSweepSnipeGame Verbose` logs each choice, `VeryVerbose` every point's weight.
