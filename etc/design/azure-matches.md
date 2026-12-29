# Matches on Azure

**Built, and live on Azure since 27 December 2026.** Hosting, cancelling, leaving and the cleanup all worked from the game. Not tried yet: two players on different networks, and the four-hour limit. How the [match service](match-service.md) starts a server per match on Azure, and what lets it face the internet. Once it all is, fold this into match-service.md.

## What happens

1. *Host a duel* gets a Steam ticket for this player and sends it with `POST /matches`, over HTTPS.
2. The service asks Steam who the ticket belongs to, checks the limits, and creates a container for the match. It answers at once with the join code: `202`, status `starting`.
3. The game asks `GET /matches/<code>` every 2 s until it says `ready`, with the address, or `failed`.
4. Everyone connects straight to the server's own public address on UDP 7777. The service carries no game traffic.
5. The server ends itself after two minutes without players, as it does now. The service then deletes the container.
6. **Cancelling** while the server starts deletes it at once (`DELETE /matches/<code>`), so the player can host again. That needs no ticket: only the host knows the code until the server is ready, and then it's refused. If the game hasn't been told the code yet, the service notices that it stopped listening.

The service answers at once because a server's image has to be pulled for each match, which takes [about 40 s](#to-check-first) but could take longer than the 90 s the game waits today, or the 240 s Azure lets a request take. With the Docker host it still answers once the server is ready, so the game takes both answers.

## Azure resources

All in `sweepsnipe-rg`:

| Resource | Name | For |
|---|---|---|
| Container registry | `sweepsnipecr<suffix>` | Images of the server and the service |
| Container Apps environment | `sweepsnipe-cae` | Where the service runs |
| Container app | `sweepsnipe-ca` | The service, with HTTPS on Azure's own domain name |
| Container instance, per match | `sweepsnipe-<code>-ci` | A match's server; made by the service, not Bicep |
| Managed identity | `sweepsnipe-service-id` | The service: may manage container instances |
| Managed identity | `sweepsnipe-server-id` | Servers: may only pull images |
| Key vault | `sweepsnipe-kv-<suffix>` | The Steam Web API key |
| SQL server and database | `sweepsnipe-sql-<suffix>`, `sweepsnipe-sqldb` | [Players' stats](player-stats.md), on the free tier |
| Storage account | `sweepsnipest<suffix>`, cut to 24 characters | [Replays](replays.md#storage) of matches |
| Log Analytics workspace | `sweepsnipe-log` | The service's logs |
| Budget | `sweepsnipe-budget` | An email to the subscription's owners when a month's spending nears $50 |

Container Apps can't run the servers themselves: it takes HTTP and TCP, not UDP. An earlier version had an always-on server, `sweepsnipe-ci`, with the identity `sweepsnipe-id`. The templates no longer have them, but deploying doesn't delete them.

The Steam key is in no template: `deploy.ps1` asks for it and puts it in the key vault.

## Who may start a server

- **Hosting needs Steam.** The game calls `GetAuthTicketForWebApi`, and the service checks the ticket with `ISteamUserAuth/AuthenticateUserTicket`. The answer is a Steam ID, so a player can't pretend to be another. There are no accounts or passwords of our own.
- **Anyone on Steam may host.** The game uses Valve's shared test app (480), so any Steam user can get a ticket for it, with or without the game. What they can cost is limited by [servers at once](#limits). Once the game has [its own app id](steam.md), only people who have it can host.
- **Hosting can be kept to a list** of Steam IDs again by deploying with `-AllowedHosts`.
- **Joining needs the code and Steam:** the server lets nobody in without [an account](match-service.md#accounts).
- **On a developer's machine** nothing changes: no Steam check with the Docker host. With the Azure host, the service refuses to start without a Steam key.

## Limits

| Limit | Value | Stops |
|---|---|---|
| Servers at once | 4 | Runaway cost: this is the real ceiling |
| Running matches per player | 1 | One player taking every server |
| Matches started per player | 10 an hour | Starting and abandoning servers |
| Searches for an opponent per player | [20 an hour](matchmaking.md#limits) | The same |
| Code lookups per IP address | 120 a minute: the game asks 30 times while a server starts, and players can share an address | Guessing codes, flooding the service |
| Hosting attempts per IP address | 10 a minute | Flooding Steam's check |
| Passes per IP address | 20 a minute | The same |
| A server's life | 4 hours | Someone idling in one forever |

- The caller's IP address is the **last** entry of `X-Forwarded-For`. Azure adds that one; the caller can invent the others.
- A server ends itself at four hours (`timeout` in `entrypoint.sh`), so that doesn't depend on the service.
- Exactly one copy of the service runs, always. That keeps counting servers and starting one from overlapping, and the hourly counts and [searches](matchmaking.md) in memory. A restart forgets those, nothing else.

## In the service

- **`AzureServerHost`** is a second `IServerHost`. Tags on the container hold the join code and the host's Steam ID, so Azure stays the only record of what's running.
- **Ready** is still the line `SWEEPSNIPE READY`, read from the container's log. The service then tags the container as ready, because Azure drops old output.
- **`ServerHost`** chooses `Docker` (the default) or `Azure`. The settings are in `AzureOptions`, `SteamOptions` and `LimitOptions`.
- **Empty servers:** a server prints `SWEEPSNIPE EMPTY` once nobody has been in it for 3 s, and `SWEEPSNIPE OCCUPIED` when someone is again. The service reads that only when a player at their limit wants another match. The 3 s are for map changes, when everyone reconnects.
- **Lookups are cached** for 2 s, so many players asking don't become many calls to Azure.
- **A sweep every minute** deletes containers that have ended, never got ready in 5 minutes, or are past four hours. Azure can restart a container that crashed even when told never to, so a crash counts as ended.
- **The service's rights** are Azure Container Instances Contributor on the resource group, and Managed Identity Operator on `sweepsnipe-server-id` only. It can't touch the rest of the subscription.

## In the game

- `FMatchService` gets a ticket (`FSteamTicket`) for the identity `sweepsnipe-match-service`, sends it as `Authorization: Steam <hexadecimal>`, and polls. It never logs the ticket, and only sends it over HTTPS or to this machine.
- It sends a ticket whenever Steam is running, and none otherwise. The service says if it needed one, and *Host a duel* then says Steam is needed.
- It has a message for each refusal: no valid ticket (401), not allowed to host (403), already hosting (409), too many matches (429), Steam isn't answering (502).
- While a server starts, it puts up with a few lost answers in a row.
- A player who leaves a match they hosted can host another at once if it's empty: the service deletes the old one. If someone else is still in it, they have to wait until it's empty.
- Packaged games ask the container app (`MatchServiceUrl` in `DefaultGame.ini`), and the project run through the editor's binary asks this machine (`EditorMatchServiceUrl`). If the environment `sweepsnipe-cae` is ever deleted, a new one has another address, and games already sent out can't host or join by code.

## Cost

US West 2 list prices, December 2026, before tax and traffic:

| | |
|---|---|
| A server (1 vCPU, 2 GB) | About $0.05 an hour, from the start of the image pull |
| The service, always on | About $6 a month |
| Registry | About $5 a month |
| Worst case: 4 servers that never stop | About $145 a month more |

The budget only sends email; it doesn't stop anything.

## To check first

These could change the design, so they come before the rest:

1. ~~How long a server takes to start on Azure.~~ **37 to 41 s** from asking to ready, in five starts in South Central US (December 2026): about 6 s until Azure begins, 13 to 17 s to pull the image (246 MB compressed), 9 to 10 s to start the container, and the rest for the server to load and the service to notice. Short enough to need no warm servers. A much bigger image would change that.
2. ~~Whether Steam checks tickets for app 480 with an ordinary Web API key.~~ **It does,** at `api.steampowered.com`, though Valve's documentation doesn't say so.
3. **That an ended container stops billing** before it's deleted. Azure's documentation suggests so.

## Building it

1. The check above that's still open: billing.
2. ~~The service: status and polling, limits, `AzureServerHost`, Steam check, with tests.~~ Done.
3. ~~The game: ticket, polling, messages.~~ Done.
4. ~~Bicep and `deploy.ps1`.~~ Done.
5. ~~Deploy.~~ Done. Play a match between two networks.

## Not included

More than one region, bans, and protection from attacks on a server's own address.
