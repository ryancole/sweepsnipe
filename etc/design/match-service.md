# Hosting and the match service

Every match runs on a dedicated server of its own. The game can't run one: *Host a game* asks the match service to start a server, then joins it like anyone else. So nobody has a host's advantage, a match survives its host leaving, and players need no router setup.

## What happens

1. The menu sends the map to the service (`FMatchService`): `POST /matches`.
2. The service (`src/MatchService`) starts a server container for it and waits until the server says it takes players.
3. It answers with a **join code** and an **address**. The game connects to the address and shows the code in the [lobby](#the-lobby).
4. Others type the code, which the game looks up with `GET /matches/<code>`. With Steam running, the host can also invite friends: a Steam lobby carries the code and address, and no game traffic goes through Steam. The game also sends the service a Steam ticket, which only [the Azure host](azure-matches.md) asks for, and gets a pass that tells the match's server [who the player is](#accounts).
5. A server that has had nobody connected for two minutes ends, and its container goes with it. Bots don't count.

That's for playing with someone you know. To play a stranger, see [matchmaking](matchmaking.md).

## Accounts

A player's account is their Steam ID. There are no passwords or accounts of our own, and this is what [stats and ratings](player-stats.md) are kept under.

1. Before connecting, the game sends the service a Steam ticket: `POST /matches/<code>/pass`. It does so for hosting, join codes and Steam invites alike.
2. The service checks it with Steam and answers with a **pass**: the Steam ID, signed for that match (`PassSigner`).
3. The game joins with `?Pass=...`. The server checks the signature (`SweepSnipeMatch/Game/PlayerPass`) and notes the ID on the player state: `ASweepSnipePlayerState::GetAccountId`, on the server only.

- **Nobody plays without an account.** The server refuses anyone without a valid pass (`ASweepSnipeGameMode::PreLogin`). If the game can't get one, it goes back to the menu and says why.
- **Join by code or invite.** An address alone has no pass, so it only works with a server for testing.
- **Keep stats under the account ID** (`GetAccountId`), never a name: anyone can claim one. Bots have none.
- **Each match has its own key,** which its server gets as `SWEEPSNIPE_PASS_KEY`. It's derived from the Steam Web API key and the join code, so the service needs no second secret and remembers nothing. A new Steam key makes later passes useless in matches already running.
- **A pass lasts as long as its match,** as everyone may have to reconnect with it when the map changes. Nobody can read it on the way, as the traffic is [encrypted](#encryption). The ticket itself never goes to a match's server.
- **For testing, a server can let anyone in.** That takes `SWEEPSNIPE_ALLOW_ANYONE=1`, which the service sets for its servers when it has no Steam key, or running through the editor's binary, as `launch.ps1` does. Any other server without a key lets nobody in. The Azure host can't run without a Steam key, so its servers always check.

## Encryption

Everything between a player and a match's server is encrypted, voices included: AES-256-GCM, by the engine's `AESGCMHandlerComponent` plugin.

1. With the pass, the service gives the player a **traffic key** (`PassSigner.TrafficKeyFor`). It's made from the match's key and their Steam ID, so each player has their own in each match, and the server can work it out by itself. The game keeps it in `USweepSnipeGameInstance`; it never goes to the server.
2. The game opens the connection with its Steam ID, as the engine's `EncryptionToken`. The server makes the key from that (`SweepSnipeMatch/Online/MatchEncryption`), and both encrypt from there on. Only then does the game send its pass.
3. The server checks that the pass and the key are the same player's (`ASweepSnipeGameMode::Login`), so a stolen pass is no use without its key.

- **Servers refuse whoever doesn't encrypt** (`net.AllowEncryption=2` in `DefaultEngine.ini`), except those that [let anyone in](#accounts) for testing: without the match service there are no keys.
- **Deploy the service and the server, and release the game, together.** The plugin changes what every packet looks like, so a game from before it can't join a server with it, or the other way round.
- **Someone listening can still see** the Steam ID a connection opens with, who talks to which server, and how much.
- **It's against listening, not against someone who can change packets on the way.** The engine's plugin encrypts all it sends, but takes unencrypted packets too, at any time. Someone in between could slip those in, or pose as the server and get the pass; the key never travels this way, so they still couldn't read the match or play as that player.
- **It adds 28 bytes to each packet.**
- `ss.Join <code>` in the console joins as the menu does, for trying this from a script. The log says *Traffic with the server: encrypted*.

## The lobby

Hosting or joining takes you to a lobby, unless a match is already being played. It isn't a level or server of its own: it's a phase of the match's server (`EDuelPhase::Lobby`) in which nobody has a pawn, and the client shows `SLobby` over the level.

- **Players pick their [team](teams.md)** and the host sets bots and the kills to win.
- **The match starts once everyone is ready** and both teams have somebody. Bots always are ready.
- **When it ends,** the result shows for 8 s (`DuelMatchOverSeconds`) and everyone goes back to the lobby, to get ready for another. It says who won the last one.
- **When a person leaves the lobby,** whoever is left is no longer ready. A match goes on until a team has nobody left, which takes everyone back to the lobby.
- **Someone who joins during a match** plays at once: see [teams](teams.md#rules). Up to eight people fit.
- **Each player's [rating](player-stats.md#rating)** is at the right of their row, with the icon of their rank. After a rated match it also says [what that did to it](player-stats.md#showing-changes).
- **Behind it** is a fixed view of the map, set per map in `USweepSnipeSettings::Maps` (`LobbyView...`) and shown by `ASweepSnipeCameraManager`. The menu is on the left and the options and the teams on the right, where the view is darkened, so frame what matters in the middle.
- **The host can change the map,** under *Match options*, in the column left of the teams, where every map is listed. That's whoever has been there longest. A new map keeps the server, and so the join code and address, and the host stays host (`ASweepSnipeGameMode::ChangeMap`).
- **Nobody reconnects when the map changes.** It's Unreal's seamless travel: everyone stays connected and passes through an empty level, each loading the new map at their own pace. `SLobby` stays on screen, covers the level and says who is still loading (`ASweepSnipePlayerState::IsChangingMap`). Until they've all loaded it, the match can't start and the map can't change again.
    - Everyone gets a new controller and player state on the new map. What a player keeps is in `ASweepSnipePlayerState::CopyProperties` (they have to get ready again), and what their game keeps, such as the lobby screen, in `ASweepSnipePlayerController::TakeOverFrom`. Bots don't come along: the new map gets its own.
    - The engine still makes everyone reconnect in the editor's play mode, unless `net.AllowPIESeamlessTravel` is 1, and on a server that has been up for two days. The host stays host then too.
    - Joining a match and leaving one do have a loading screen: they're a change of server, which can't be seamless.
- **Keeping someone waiting** has a limit: once only one person isn't ready, they have 60 s (`DuelReadySeconds`) before they're removed. Someone alone with a bot can take as long as they like.
- **A [matchmade](matchmaking.md#a-matchmade-server) lobby** has no host or join code, and sends home whoever is left alone in it.
- **Joining, getting ready and the start** play a sound, also in the background, and flash the window if it doesn't have the focus.
- **Readiness** is on the player state (`ASweepSnipePlayerState::IsReady`), set through `ASweepSnipePlayerController::Server_SetReady`. `ASweepSnipeDuelGameMode` starts the match.

## The pieces

- **The service keeps no record of matches.** Join codes are labels on the containers, so it can restart without losing any. Only [searches for an opponent](matchmaking.md) are lost, and games start those again.
- **`IServerHost` is where servers run.** `DockerServerHost`, the default, runs them on the service's own machine. `AzureServerHost` starts an Azure container instance per match: see [azure-matches.md](azure-matches.md), which isn't finished.
- **Which service the game asks:** packaged games ask the one on Azure (`USweepSnipeSettings::MatchServiceUrl`, set in `DefaultGame.ini`). Run through the editor's binary, as `launch.ps1` does, it asks `http://127.0.0.1:8080` (`EditorMatchServiceUrl`). `-MatchService=<url>` overrides both.
- **[Crash reports](crash-reports.md)** of players' games come to the service too: `POST /crashes`.
- **Server settings** are environment variables of its image, read by `scripts/server/entrypoint.sh`: `MAP`, `PORT`, `EMPTY_EXIT_SECONDS`, `MAX_LIFE_SECONDS`. `MAP` is required.
- **There's no default map.** A server or game asked for a map that isn't there logs an error and exits with status 1, as does a server that isn't given one (`USweepSnipeGameInstance`). The game itself starts at the main menu, and comes back to it after a disconnect.
- **Ready** is the line `SWEEPSNIPE READY` on the server's output, printed even by Shipping builds. So are `SWEEPSNIPE EMPTY` and `SWEEPSNIPE OCCUPIED`, which only the Azure host reads.
- **Tests:** `dotnet test src/MatchService.Tests`. They need neither Docker nor Azure. Those of the [stats database](player-stats.md#the-pieces) are skipped without a SQL Server.
- **Clients and servers must be built from the same commit.** The service runs one image, `sweepsnipe-server:latest`.

## Before it goes on the internet

This is about the Docker host. The Azure one has [its own protection](azure-matches.md).

- **Anyone who reaches the service can start servers,** up to a fixed number (`MaxServers`, 4).
- **It has full control of the machine's Docker** through its socket. That's fine on a developer's machine only.
