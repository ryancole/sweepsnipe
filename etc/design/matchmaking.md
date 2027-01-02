# Matchmaking

*Find a match*, under *Matchmaking* in the main menu, pairs two strangers of about the same [rating](player-stats.md#rating) and starts a server for them. These are the only rated matches.

## What happens

1. The game starts a search with a Steam ticket: `POST /search`. The service answers with a random id for it.
2. The game asks how it's going every 2 s: `GET /search/<id>`. Meanwhile the player sees [the search screen](#the-search-screen), or goes on to look at their stats or change settings. Hosting, joining or accepting an invite ends the search.
3. The service pairs two searches, picks a map at random and starts a server, which takes [about 40 s on Azure](azure-matches.md#to-check-first).
4. Once the server takes players, both games are told its code and address, and join [like anyone else](match-service.md#accounts), each with a pass.
5. In the lobby both get ready. After a match they're back in it, where they see [what it did to their ratings](player-stats.md#showing-changes), for a rematch, also rated, or to leave and search again.

| `status` | Meaning |
|---|---|
| `searching` | Nobody suitable yet |
| `starting` | There's an opponent, and a server is starting |
| `full` | There's an opponent, but every server is taken. The service tries again every 10 s |
| `ready` | With the `code` and `address` |
| `failed` | No server would start, three times in a row |

`404` means the service doesn't know the search, as after a restart. The game then starts another.

## The search screen

*Find a match* opens how the search is going at the right of the menu (`SMainMenu`, `EPage::Searching`): for how long, and *Stop searching*. Behind it the fight fades into a dark blue Earth that turns once in four minutes (`UI/SGlobe`), as opponents can be anywhere. *Back* leaves the search running, and other pages show it at the bottom.

- **The globe is a material for Slate,** `M_Globe`, which works out the whole sphere in its shader. `scripts/editor/create_globe.py` makes it.
- **Its map is our own,** drawn by `scripts/blender/create_globe_map.py` from two files in the public domain: Natural Earth's outlines of land, and NASA's Blue Marble for the relief. The script says where to get them.

### Where the game is played

Warm dots on the globe glow wherever people play, brighter and larger where they play more. They come from `PlayRegions` in [the database](player-stats.md#the-database), and a game asks for them (`GET /regions`) when its player first searches after the menu opens, so at most once per match.

1. A player who joins a match asks the service for a pass. It looks their address up in a file of its own, so no other company is told, and keeps the place, to the degree (about 100 km), in memory (`PlayerPlaces`).
2. When the match's result is stored, both places go into the averages, in the same transaction. So the dots count what stats count: matches between two people, never bots.

- **The Earth is in areas about 550 km wide** (`PlayRegions.Of`), and each has a row with the average place of its players and how many it's of. The average runs on the sphere, or an area on the 180th meridian would end up on the wrong side of the Earth.
- **It says nothing about anyone:** no account, address or match is kept with it, so there's nothing to delete for [a player who asks](player-stats.md#deleting-a-players-data). An area only shows once it has counted 5 players (`GlobeDot.MinPlayers`), and the answer has no counts, only how areas compare. With few players around, a lone dot can still hint at where one of them lives.
- **Averages are of all time.** If the dots should follow where players are now, let old matches count less.
- **The file is DB-IP's City Lite,** which `scripts/server/get-places.ps1` downloads each month for `run-service.ps1 -Stats` and `deploy.ps1`, into the service's image. It knows the city an address belongs to, not where someone is, and a VPN's address is the VPN's. Without the file nothing is counted.
- **Its license, CC BY 4.0, asks us to name them** wherever the dots show: the line at the bottom right.
- **After a restart** the service doesn't know where players of running matches are, and doesn't count them.
- **On a developer's machine** every address is a private one, so there are no dots unless you put rows in the table. **Not tried yet:** on Azure, with real addresses.

`UI/SGlobe` draws the dots over the globe with a material of their own, `M_GlobeDot`. `FGlobePoint` works out where they are, with the same numbers as the globe's shader.

## Who plays whom

- **Close ratings first, then anyone.** Two players match if their ratings are within 100 points. That grows by 10 for each second waited, and after 60 s anyone will do.
- **The longer wait of the two counts.** Someone who has waited a minute gets the next player who comes, rather than both waiting for a third who may never.
- **Whoever has waited longest chooses first,** and gets the closest rating there is.
- **A rating may take a minute to read,** while [the database wakes](player-stats.md#where-it-runs). Until it's known, a player only matches once anyone will do. So a database that's down slows matchmaking but doesn't stop it.

These numbers are guesses, in `MatchmakingOptions`, to tune once there are players.

## Giving up

- **Stopping the search** (`DELETE /search/<id>`) while the server starts deletes the server. The other player goes on searching and keeps the time they've waited.
- **A game that hasn't asked for 15 s is gone,** which counts as stopping.
- **One search per player.** A new one replaces the old.
- **Whoever ends up alone in the lobby** for 90 s (`MatchmadeAloneSeconds`) is sent back to the menu. Nobody else can join, so the server would only take up a place.

## A matchmade server

`SWEEPSNIPE_MATCHED_PLAYERS` holds the two Steam IDs. It makes a server matchmade (`SweepSnipeMatch/Game/MatchedPlayers`):

- **It takes only those two,** each with their pass, so knowing the address or code doesn't help anyone else. The game doesn't show the code either.
- **It has no host,** so nobody can change the map or add a bot.
- **It marks its results as rated.** Those of other servers count in stats, but change no rating.

Players can't set it: `POST /matches` ignores it. Without a Steam key, as on a developer's machine, nobody has an account, and it's `anyone`.

## Limits

- 20 searches per player an hour. One that's stopped before there's an opponent doesn't count.
- 120 questions a minute per IP address: a game asks 30.
- The [servers at once](azure-matches.md#limits) are shared with hosted matches. A server someone hosts and has left doesn't keep them from searching.
- With `-AllowedHosts`, only those players can search, as it starts servers.

## In the service

- `Matchmaker` holds the searches, in memory: a restart forgets them. `Tick` does everything, once a second, and never waits, so tests can drive it with a clock of their own. `MatchmakerLoop` calls it.
- It works only while one copy of the service runs, like [the limits](azure-matches.md#limits).
- `MatchmakingOptions.Maps` lists the maps. **Add new maps there.**

## In the game

- `Online/MatchSearch` (`FMatchSearch`) asks the service. `USweepSnipeTravelSubsystem` owns it and joins the match.
- `SMainMenu` shows how the search is going at the bottom of every page.
- To try it on one machine: `run-service.ps1`, then `launch.ps1 -Menu -Clients 2`. Without a Steam key everyone is 1200 and nothing is recorded.

## Weak spots

- **Two friends who search at the same time** will often get each other while there are few players, and rematches are unlimited. But [only so many a day change ratings](player-stats.md#rating). So climbing the [leaderboard](player-stats.md#the-leaderboard) by trading wins takes many days or many accounts. It isn't impossible.
- **Players who just left each other** can be paired again if nobody else is searching.

## Not included

More than one region, choosing maps, parties, and modes other than the duel.
