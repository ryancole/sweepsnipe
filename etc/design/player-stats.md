# Player stats

**Designed in December 2026. Everything is built, and on Azure since 28 December 2026. Not tried there yet: a match between two people.** How results of matches are recorded under a player's [account](match-service.md#accounts), and read back. Once it's built, rewrite this as how it works.

Steam proves who a player is, but it can't hold a history of matches, and we can't define stats on Valve's test app (480). So stats are in a database of our own. With our own app id, Steam's achievements and leaderboards can be fed from it.

## What happens

1. The match's server counts what each player does while the match is in play.
2. When the match is over, it sends the result to the match service: `POST /matches/<code>/results`, signed with the key it already has for checking passes.
3. The service checks the signature and the numbers, and stores the match. **Only the service touches the database.** Servers face players, so they get no way in.
4. The game asks the service for the player's own stats with a Steam ticket: `GET /stats`. The service adds them up from the stored matches.

Playing never depends on any of this. If the service or the database is down, matches run as before and the result may be lost.

## What counts

| Match ends by | Recorded as |
|---|---|
| A team reaching the kills to win | A win for those on it, a loss for the others |
| A team having nobody left during play, whatever the score | A loss for them, a win for the others |
| Everyone dropping out within 2 s of that | Nothing: more likely our server or network than them |
| Someone leaving during the countdown | Nothing |
| Anything, if there was a bot in it at any time during play | Nothing |
| The server crashing or reaching its four hours | Nothing |

- **The 2 s are short on purpose** (`BothLeftSeconds`). Someone whose opponent has left may well leave next, and that mustn't undo their win.
- **In a match with [teammates](teams.md),** whoever leaves during play has lost, even if their team goes on to win. Whoever joins late counts like the others.
- **Leaving and losing the connection look the same** to the server, so both are a loss. Otherwise pulling the plug would save a losing player's record.
- **Only matches between people count.** The server doesn't count those with a bot, and the service refuses a result without two accounts.
- **Players without an account aren't recorded,** so neither is anything on a server that lets anyone in.
- **Only [matchmade](matchmaking.md) matches change ratings.** People choose their opponents by code or invite, so two friends could trade wins. Those matches still count in all other stats.
- **Kills, wins and so on aren't fit for a public ranking,** as they include matches between friends. So the [leaderboard](#the-leaderboard) goes by rating, which is harder to fake but not impossible: see [matchmaking's weak spots](matchmaking.md#weak-spots).

## What's counted

For each player, only while the match is in play:

| Stat | Meaning |
|---|---|
| Kills | As the score counts them |
| Friendly kills | Teammates killed. They aren't among the kills. A team's points are its kills less these |
| Deaths | Including by their own doing and by teammates |
| Kills by weapon | Rifle, grenade, rocket, melee. They add up to the kills |
| Headshot kills | Rifle kills to the head |
| Shots fired | Rifle shots the server accepted |
| Shots hit | Rifle shots that hit at least one player. Hitting two is still one. The winning shot counts, though it hits just after the match is won |

Accuracy, kills per death and win rate are calculated, never stored. Assists aren't stored, though matches with teammates have them. The [rating](#rating) is worked out by the service.

Anything not counted now can't be worked out for old matches later. Anything that is can be shown whenever we like.

## Rating

Every recorded [matchmade](matchmaking.md) match changes both players' rating, by the Elo system chess uses (`Rating` in the service). Everyone starts at 1200.

- **Beating someone better gives more** than beating someone worse. The chance to win expected of a player is `1 / (1 + 10^((opponent - own) / 400))`, so 400 points more means winning 10 times as often as losing.
- **A match changes a rating by `K * (result - chance)`,** rounded, where the result is 1 for a win and 0 for a loss. Between equals that's half of K.
- **K is 40 in a player's first 30 rated matches, then 20,** so new players soon get near where they belong. When only one of the two is new, one gains more than the other loses, as in chess.
- **Only who won counts,** not the score. Leaving is a loss like any other.
- **Only so many matches with the same opponent count,** or two friends could trade wins. Of those within 24 hours the first 3 count fully, the next 3 by half, and more not at all, whoever wins (`Rating.Share`). A match that doesn't count changes nobody's rating and isn't one of the 30, but is in all other stats. Once a counted one is a day old, there's room for another. The numbers are guesses: with few players around, honest ones meet often too.
- **A rating is stored,** in [`Players`](#the-database), with how many rated matches made it. So it's one row to look up, as for a website, and old matches can be deleted without changing it.
- **It changes in the same transaction that stores the match,** so a result sent twice can't count twice. The player's row is locked meanwhile, so two results at once can't lose a change either.
- **Each match also keeps its change** (`RatingChange`), as a record. The rating isn't worked out from it.
- **Changing the numbers above** affects only later matches. Unrated matches have no change and don't count toward the 30: those by code or invite, those beyond the limit for one opponent, and those from before there were ratings. Between ratings and matchmaking, for a day in December 2026, every match was rated.
- **Players see their own rating** in their *Profile*, on the button that leads there at the top right of the main menu (`UI/SProfileButton`), and everyone's in the lobby, both with the icon of [the rank](#ranks). [Matchmaking](matchmaking.md) uses it to find opponents.
- **After a match the lobby shows what it did:** `+20` or `-20` under each player's rating, and for your own an animation with the icon of your rank. See [below](#showing-changes).

### Ranks

A rank is the bracket a rating is in, with an icon. There are 42, named after military ranks, most with several grades.

| Rank | Grades | From | Fourth grade |
|---|---|---|---|
| Recruit | 1 | Anything below 1050 | |
| Apprentice | 2 | 1050 | |
| Private | 2 | 1100 | |
| Corporal | 2 | 1150 | |
| Sergeant | 3 | 1200. Everyone starts here | |
| Gunnery Sergeant | 4 | 1275 | Master Sergeant |
| Lieutenant | 4 | 1375 | First Lieutenant |
| Captain | 4 | 1475 | Staff Captain |
| Major | 4 | 1575 | Field Major |
| Commander | 4 | 1675 | Strike Commander |
| Colonel | 4 | 1775 | Force Colonel |
| Brigadier | 4 | 1875 | Brigadier General |
| General | 4 | 1975 | 5 Star General, from 2050 |

- **Each grade is 25 points,** so beating two or three equals is a promotion, and losing points can cost a rank.
- **They're only a way of showing the rating,** so they're in the game alone (`UI/PlayerRank`). The brackets are guesses, to tune once there are enough players.
- **The names are Halo 3's,** chosen by the project's owner in December 2026 as an exception to taking no names from Halo. Most are ordinary military ranks.
- **The icons are our own,** inspired by the same insignia but never copied from them: `RankSergeant2.svg` and so on, in `Content/SweepSnipe/UI`. `scripts/art/make_rank_icons.py` draws them. The marks underneath count the grades after the first.
- **In the lobby** each player's row ends with their icon and rating, without the rank's name. Bots have none, nor does anyone without an account or until the service has answered.

The match's server asks the service for each player's rating as they join, and again once a result is stored: `POST /matches/<code>/ratings` with `{"account": "7656..."}`, signed as [results](#reporting-a-result) are, gets `{"rating": 1264}`. The server puts it on the player state, which everyone in the match gets. While the database wakes, it asks again for 3 minutes. That means joining a lobby can wake the database, unless the service remembers the player.

### Showing changes

In the middle of the lobby (`UI/SRatingChange`), your rating counts from the old one to the new under the icon of your rank, and a bar shows how far it is to the next. Reaching another rank on the way changes the icon there and then: a promotion stamps the new one onto the old with a burst of gold, and in a demotion the old one drops off. It takes 2.4 s, and the result stays.

The match's server takes the difference between the rating it knew and the one it gets once the result is stored (`ASweepSnipePlayerState::SetRating`), so the service needs nothing more for it.

- **It comes a moment after the lobby does,** as a win is only final, and sent, [once the result screen ends](#not-losing-results). It takes longer if the database has to wake.
- **It stays until the next match starts,** also when the opponent leaves.
- **Nothing shows** if the rating from before the match never arrived, or if it didn't change: beating someone more than 600 points worse can round to 0, and [only so many matches with one opponent count](#rating).
- **Whoever leaves before it comes** doesn't see it, nor does someone who loses by leaving. Their *Profile* has their new rating.

### The leaderboard

*Leaderboard*, under *Matchmaking* in the main menu, shows a player's own place, such as #14 of 230, with their rank, and the 10 best players by name.

- **Everyone who has finished a rated match has a place,** however few. Players with the same rating share the better one.
- **It's public to players:** anyone with a Steam ticket sees the names and ratings of the best 10. The answer never holds a Steam ID, and nobody else's place.
- **Names come from Steam** (`SteamNames` in the service, with its Web API key), as they aren't stored, and are remembered for an hour. If Steam doesn't answer, the page shows the ratings without names.
- **Trading wins to climb it** is [limited](#rating), but not impossible: see [matchmaking's weak spots](matchmaking.md#weak-spots).

## The database

Six tables. There is none of totals such as wins and kills: adding up one player's rows is quick with the index, however many others there are. But **deleting matches takes them out of those totals**. Before doing that, store the totals in `Players` as well.

- **`Matches`**, one row each: when, mode, map, seconds in play, kills to win, how it ended.
- **`MatchPlayers`**, a row for each player of a match: the account, their team, who won, [what's counted](#whats-counted), and the change to their [rating](#rating).
- **`Players`**, one row for each player who has played a rated match: their account, rating and number of rated matches. Anyone else is at 1200.
- **`Replays`**, one row for each match whose [replay](replays.md) was stored.
- **`Clips`**, one row for each [clip](replays.md#clips) a player has saved.
- **`PlayRegions`**, one row for each area of the Earth where a match was played from, with the average place: see [the globe](matchmaking.md#where-the-game-is-played). Nothing in it belongs to a player.

The columns are in [`StatsDb`](../../src/MatchService/StatsDb.cs).

### Changing it

The service uses Entity Framework Core, and its migrations are the versions of the database. A table in it, `__EFMigrationsHistory`, says which it has.

1. Change `StatsDb` or its classes.
2. From the repository's root: `dotnet tool restore`, then `dotnet ef migrations add <Name> --project src/MatchService`. Read what it made, above all for anything that drops data.
3. `run-service.ps1 -Stats` applies it to the local database. `deploy.ps1` does so on Azure, before the new service starts.

- **The service never applies migrations.** It may only add and read rows, change those of `Players`, `Replays` and `PlayRegions`, and delete clips. Whoever runs the scripts changes the tables.
- **The old service runs for a moment on the new tables,** so a migration mustn't break it. When `Players` came, a rated match that ended in that moment didn't reach it, though its `RatingChange` is there. To remove a column, first deploy a service that doesn't use it.
- **Never edit a migration that's been deployed.** Add another.
- A test fails if `StatsDb` has a change without a migration.

- **A Steam ID fits `bigint`:** individual accounts are 17 digits starting 7656, below its limit.
- **Names aren't stored.** They change, and Steam has the current one.

### Deleting a player's data

`scripts/server/delete-player.ps1 <Steam ID>`, on this machine, or with `-Azure` there. It shows what there is, asks, and deletes. `-WhatIf` only shows.

| | |
|---|---|
| `MatchPlayers` | Their `AccountId` is cleared. The rows stay, so opponents keep their matches and stats |
| `Players`, `Clips` | Their rows are deleted |
| `Replays`, and everyone's `Clips` of them | Deleted for every match they played, [as those show them](replays.md#privacy) |
| `recent/<match id>`, `kept/<match id>` | The same, also if the database doesn't know of a file |
| [Crash reports](crash-reports.md#privacy) | Those that name their Steam ID are deleted |

- **The account is cleared last,** once the files are seen to be gone. Until then it says which matches they're of, so after failing halfway, run it again.
- **The match service is stopped meanwhile,** and started again also if it fails. It remembers what it has read for up to a day (`CachedResultStore`), and could show the player still, or save a clip of a replay that's gone. Restarting makes it forget without giving anyone a way to tell it to. It takes a minute or so on Azure: nobody can host, join or search, but matches go on, and servers try for 3 minutes to send results.
- **Not within 25 minutes of their last match,** as its server may have a link to upload its replay with. It says when to try again. If they play again later, there's new data.
- **It runs as the administrator,** and the service gets no more rights than it had. On Azure that's whoever ran `deploy.ps1`: the database's administrator, and since the storage takes no keys, Storage Blob Data Contributor on `replays` and `crashes`, which `resources.bicep` gives them.
- **What it can't reach:** Azure's backups of the database, kept for 7 days by default, the service's logs, kept for 30, copies of a replay on the opponent's machine, and videos.
- `src/PlayerDeletion` does the work (`PlayerData`), with tests in `MatchService.Tests`. It isn't part of the service.

Tried with a database, storage and a stand-in for the service on a developer's machine. **Not tried on Azure:** stopping and starting the service there, its roles and the firewall.

### Where it runs

**Azure SQL Database**, serverless, on its free tier. The service is already .NET on Azure and can sign in with its managed identity, so there's no password. As of December 2026, [Microsoft gives](https://learn.microsoft.com/en-us/azure/azure-sql/database/free-offer?view=azuresql) each free database 100,000 vCore seconds a month and 32 GB, for as long as the subscription lasts. There's no uptime guarantee, and it's meant for development, so reconsider before release.

- **It pauses after an hour without use,** going by what Azure shows for it (its documentation says 15 minutes, and it can't be set), and [waking takes about a minute](https://learn.microsoft.com/en-us/azure/azure-sql/database/serverless-tier-auto-pause-resume?view=azuresql). Meanwhile connections fail with error 40613. The retries below are for that, not only for outages.
- **The free amount is about 55 hours awake a month** at the least it uses, half a vCore. A match on its own keeps it awake for at least an hour, so that's at most 55 separate wakes. Matches close together share one.
- **Nothing may keep it awake.** An open connection does, so the service connects with `Pooling=false`, and `/health` never touches the database.
- **When the free amount runs out, it stops until next month** (`freeLimitExhaustionBehavior: AutoPause`), and results until then are lost. That can't cost anything. Switching to paying for the excess (`BillOverUsage`) is one setting, but can't be undone. Do it once people rely on their stats.

PostgreSQL would do as well, but its smallest Azure server is paid for around the clock.

## Reporting a result

```
POST /matches/7K3M-Q2XP/results
X-SweepSnipe-Signature: <hexadecimal HMAC-SHA1 of the body>

{
  "id": "0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c11", "mode": "Duel", "map": "Drydock", "seconds": 312, "killsToWin": 5, "endedBy": "score", "rated": true,
  "players": [
    {"slot": 0, "team": 0, "account": "76561198000000001", "won": true, "kills": 5, "friendlyKills": 0, "deaths": 3, "rifleKills": 4, "headshotKills": 3,
     "grenadeKills": 0, "rocketKills": 0, "meleeKills": 1, "shotsFired": 21, "shotsHit": 9},
    {"slot": 1, "team": 1, "account": "76561198000000002", "won": false, ...}
  ]
}
```

| Answer | Meaning | The server then |
|---|---|---|
| 204 | Stored, now or before | Forgets it |
| 400 | Makes no sense | Logs it and gives up |
| 401 | Wrong signature | Logs it and gives up |
| 429, 503 | Too many requests; the database is waking or down | Tries again |

- **The key** is the match's own, `SWEEPSNIPE_PASS_KEY`. The service works it out from the code again, so it still remembers nothing, and it doesn't matter if the container is already gone. A result is JSON and a pass signs only digits, so neither signature can stand in for the other. HMAC-SHA1 is what the engine has, as for passes.
- **`rated` is the server's word** that the match was [matchmade](matchmaking.md#a-matchmade-server). Without it, as from an older server, a result isn't rated.
- **The match ID makes retries harmless.** One server hosts many matches under one code, so the code can't be the ID. Both tables are written in one transaction, and an ID that's already there counts as stored.
- **The service checks** that the map and mode are plain names, there are at least two players in different slots, on two teams, the winners are all on one, only a duel is rated, numbers are in a sensible range, the weapons add up to the kills, and all players have an account. `mode` is `Duel` for two players, else `Teams`.
- **A server is trusted beyond that.** Someone who took one over could invent results. They couldn't touch stored ones: the service may only add and read matches.

### Not losing results

- **Wait for the end of the result screen.** Two blows can cross, and the second counts even after the winning kill (`FDuelRules::OnKill`, `bAnswer`), which can put the match back in play. So a win is final when `MatchOver` ends, or when someone leaves during it.
- **Close the record first in `Logout`.** What follows resets the scores and gives up the slot.
- **The queue outlives the map.** Changing the map replaces the game mode, so results wait in a game instance subsystem.
- **Try for 3 minutes,** every 10 s. That's long enough for the database to wake.
- **A server with results waiting isn't empty yet.** It neither says `SWEEPSNIPE EMPTY`, after which the service may delete it, nor exits, until they're sent or given up. A player who hosts again right after leaving may so be told that their last match is still running, for a minute or so while the database wakes.

### Why HTTP

It's one message of about 1 KB per match, sent after play ends, so its overhead doesn't matter: waking the database takes far longer. The service already speaks it, the engine has a client, and Azure looks after the certificate. gRPC or a protocol of our own would add work and save nothing we'd notice.

If losing results in an outage becomes a problem, the service can put them in a queue before the database. Servers would still send the same request.

## Reading stats

`GET /stats`, with a Steam ticket as for hosting, answers with the player's own totals:

```json
{"matches": 41, "wins": 23, "seconds": 11800, "kills": 171, "deaths": 150, ..., "rating": 1264}
```

- **Only your own for now,** but for the [rating](#rating), which the lobby and the [leaderboard](#the-leaderboard) show. Showing others' is a decision about privacy, not only a feature.
- **503 while the database wakes.** The game shows that it's loading and asks again.
- **The profile button asks sparingly,** as asking can wake the database: when the menu opens again after a match, and when the game starts if the rating it kept, in the player's settings, is over a day old (`SMainMenu::LoadRating`).
- **The service remembers a player's stats** until their next result (`CachedResultStore`). Otherwise anyone could keep the database awake, and use up its free time, just by asking. That's right only while one copy of the service runs, as it must anyway. Changes made by hand can take a day to show.
- **Limited per IP address** too.

`GET /leaderboard` works the same way, and shares that limit:

```json
{"players": 230, "place": 14, "rating": 1234, "top": [{"place": 1, "name": "Ann", "rating": 1500, "you": false}, ...]}
```

`place` and `rating` are the player's own, and left out if they have none. The service reads all ratings at once and remembers them until the next rated result, so any number of players looking costs one reading.

## What faces the internet

There's no new server: stats are five more endpoints on the match service, which is public already.

| | Reachable | Who can use it |
|---|---|---|
| `GET /stats` | By anyone: games call it | Whoever has a valid Steam ticket, for their own stats |
| `GET /leaderboard`, `GET /regions` | By anyone: games call them | Whoever has a valid Steam ticket |
| `POST /matches/<code>/results` and `/ratings` | By anyone | Only that match's server, which has the key. Players never get it |
| The database | Its address only | The service, and whoever administers it |

[Past matches and replays](replays.md#the-service) add seven more, with the same two kinds of callers.

- **Results stay public.** Servers need a public address for players, and as far as we know an Azure container instance can't have one and be on a private network too.
- **The database could be made private,** as only the service needs it. That costs extra and probably means a new Container Apps environment, which changes [the address games already sent out use](azure-matches.md#in-the-game). So decide before release.

## The pieces

**On the server** (`SweepSnipeMatch`)
- `Game/MatchRecord`: what's counted and how a match ended, as plain logic with unit tests, like `FDuelRules`.
- `ASweepSnipeDuelGameMode` feeds it kills and shots, begins it when play does, and ends it when a result is final or someone leaves.
- `Online/ResultReporter`: the queue, and the game instance subsystem that holds it. Only a dedicated server has one. A Shipping server prints what became of each result: `SWEEPSNIPE RESULT sent`, or `lost` or `refused` with the result itself.
- `Online/RatingReader` asks for players' ratings, and `ASweepSnipeGameMode` puts them on their player states.

**Shared** (`SweepSnipe`), which can't know about the above:
- `FDeathBlow` says which weapon it was (`EWeaponKind`), on the server only.
- `USniperRifleComponent` announces shots accepted and shots that hit. The game mode listens, as it does to `UVitalsComponent::OnDeath`.

**In the game**
- `Online/StatsService` (`FStatsService`) asks for the stats or the leaderboard, with a new Steam ticket each time. While the service answers 503 it asks again every 5 s, for up to 2 minutes.
- `UI/PlayerRank` has the [ranks](#ranks). The stats page and the lobby show them.
- `UI/StatsTable` is the page's table, with the rates. *Profile* in the main menu (`SMainMenu`) shows it. `UI/LeaderboardTable` is the same for *Leaderboard*.

**In the match service**
- `StatsDb`: the tables, for Entity Framework Core. `ResultStore`: what the service does with them. The connection string is `Stats:ConnectionString`. Without one there are no stats: results get a 204 and are dropped, and `GET /stats` and `GET /leaderboard` get a 404. With one, the service needs a Steam key to start.
- `Leaderboard` works out places from everyone's ratings, and `SteamNames` asks Steam for names.
- `Rating` says what a match does to a [rating](#rating).
- `MatchResult` reads results and refuses those that can't have happened.
- `PassSigner` also checks results.
- Both hosts give servers two more variables: `SWEEPSNIPE_MATCH_CODE`, and `SWEEPSNIPE_SERVICE_URL` from the setting `ServiceUrl` of `Docker` or `Azure`. Without them or a key, a server reports nothing.

**In Azure** (`resources.bicep`, `deploy.ps1`)
- `sweepsnipe-sql-<suffix>` is a SQL server that takes only Microsoft Entra sign-ins, with whoever deploys as its administrator. `sweepsnipe-sqldb` is the free database.
- The service gets `Azure__ServiceUrl`, its own address, and `Stats__ConnectionString`, which holds no secret: it signs in as `sweepsnipe-service-id`. That's what the package `Microsoft.Data.SqlClient.Extensions.Azure` is for.
- `deploy.ps1` applies [migrations](#changing-it) before the new service, signed in as whoever is to `az`. For that it opens the firewall to their address, and closes it again. If it's cut off in between, delete the rule `deploy-...`.
- It then gives the service's identity `SELECT` and `INSERT` on the tables, `UPDATE` on `Players`, `Replays` and `PlayRegions`, and `DELETE` on `Clips`, nothing else. A new table needs a line there, and in `run-service.ps1`.
- The SQL server's firewall lets in all of Azure, other customers included, as the service has no fixed address. What protects it is that only Entra accounts we've let in can sign in. See [what faces the internet](#what-faces-the-internet).

**On a developer's machine:** `run-service.ps1 -Stats` records matches in the database `SweepSnipe` of the machine's own SQL Server, which it creates. SQL Server must allow SQL Server logins and have TCP/IP enabled, as the service in its container can't sign in with Windows. The service gets a login with the same rights as on Azure, and a new password each run. The script asks for a Steam Web API key, since without one nobody has an account.

**Tests:** `dotnet test src/MatchService.Tests` skips those of the database unless `SWEEPSNIPE_TEST_SQL` is a connection string to a SQL Server, such as `Server=localhost;Integrated Security=true;TrustServerCertificate=true`. They create a database of their own there and delete it.

## To check first

1. ~~That a Shipping Linux server can make HTTPS requests to the service.~~ **It can,** with the image as it is (December 2026): the live service's `/health` answered 200, and a site with a self-signed certificate was refused. The engine's own list of certificates is packaged with the server, so the image needs none.
2. ~~That the free tier can be created in our region and subscription.~~ It can, in South Central US.
3. That the database really pauses with `Pooling=false`.

## Building it

1. The checks above. The two that are left need Azure, so they come with step 4.
2. ~~The service: results, `ResultStore`, `GET /stats`, with tests. Then the local database.~~ Done.
3. ~~The server: the two variables, `MatchRecord`, weapons and shots, `ResultReporter`, with tests.~~ Done. A Shipping server recorded matches in a local database, against a bot, as those counted then. Not tried yet: two people.
4. ~~Bicep and `deploy.ps1`. Deploy.~~ Done. Play a match between two people.
5. ~~The page in the menu.~~ Done, before step 4.

Recording comes before showing: matches played before step 4 are gone for good.

## Before the game is released

A Steam ID and a history of matches are personal data. We'll need a privacy policy and a way for players to ask for [deletion](#deleting-a-players-data). We should also decide how long to keep matches.

## Not included

Achievements, other players' stats, places around your own, and stats per map or weapon. The tables have what stats per map or weapon need. Past matches and [replays](replays.md) have a design of their own.
