# Hosting and the match service

Every match runs on a dedicated server of its own. The game can't run one: *Host a duel* asks the match service to start a server, then joins it like anyone else. So nobody has a host's advantage, a match survives its host leaving, and players need no router setup.

## What happens

1. The menu sends the map and bots to the service (`FMatchService`): `POST /matches`.
2. The service (`src/MatchService`) starts a server container for it and waits until the server says it takes players.
3. It answers with a **join code** and an **address**. The game connects to the address and shows the code in the [lobby](#the-lobby).
4. Others type the code, which the game looks up with `GET /matches/<code>`, or the address itself. With Steam running, the host can also invite friends: a Steam lobby carries the code and address, and no game traffic goes through Steam. The game also sends the service a Steam ticket, which only [the Azure host](azure-matches.md) asks for.
5. A server that has had nobody connected for two minutes ends, and its container goes with it. Bots don't count.

## The lobby

Hosting or joining takes you to a lobby, never into a match in progress. It isn't a level or server of its own: it's a phase of the match's server (`EDuelPhase::Lobby`) in which nobody has a pawn, and the client shows `SLobby` over the level.

- **The match starts once both players are ready.** Bots always are.
- **When it ends,** the result shows for 8 s (`DuelMatchOverSeconds`) and everyone goes back to the lobby, to get ready for another. It says who won the last one.
- **When someone leaves,** in the lobby or a match, whoever is left is back in the lobby and no longer ready.
- **Someone joining while the host plays a bot** takes the bot's place, which ends that match: both are in the lobby. A duel between two people takes nobody else.
- **Behind it** is a fixed view of the map, set per map in `USweepSnipeSettings::Maps` (`LobbyView...`) and shown by `ASweepSnipeCameraManager`. The panel covers the left, so frame what matters right of the middle.
- **The host can change the map and the bot.** That's whoever has been there longest. A new map keeps the server, and so the join code and address: everyone reconnects to it, and the host stays host (`ASweepSnipeGameMode::ChangeMap`).
- **Keeping someone waiting** has a limit: once one player is ready, the other has 60 s (`DuelReadySeconds`) before they're removed. Someone alone with a bot can take as long as they like.
- **Joining, getting ready and the start** play a sound, also in the background, and flash the window if it doesn't have the focus.
- **Readiness** is on the player state (`ASweepSnipePlayerState::IsReady`), set through `ASweepSnipePlayerController::Server_SetReady`. `ASweepSnipeDuelGameMode` starts the match.

## The pieces

- **The service keeps no state.** Join codes are labels on the containers, so it can restart without losing matches.
- **`IServerHost` is where servers run.** `DockerServerHost`, the default, runs them on the service's own machine. `AzureServerHost` starts an Azure container instance per match: see [azure-matches.md](azure-matches.md), which isn't finished.
- **Which service the game asks:** packaged games ask the one on Azure (`USweepSnipeSettings::MatchServiceUrl`, set in `DefaultGame.ini`). Run through the editor's binary, as `launch.ps1` does, it asks `http://127.0.0.1:8080` (`EditorMatchServiceUrl`). `-MatchService=<url>` overrides both.
- **Server settings** are environment variables of its image, read by `scripts/server/entrypoint.sh`: `MAP`, `BOTS`, `BOT_DIFFICULTY`, `PORT`, `EMPTY_EXIT_SECONDS`, `MAX_LIFE_SECONDS`.
- **Ready** is the line `SWEEPSNIPE READY` on the server's output, printed even by Shipping builds. So are `SWEEPSNIPE EMPTY` and `SWEEPSNIPE OCCUPIED`, which only the Azure host reads.
- **Tests:** `dotnet test src/MatchService.Tests`. They need neither Docker nor Azure.
- **Clients and servers must be built from the same commit.** The service runs one image, `sweepsnipe-server:latest`.

## Before it goes on the internet

This is about the Docker host. The Azure one has [its own protection](azure-matches.md).

- **Anyone who reaches the service can start servers,** up to a fixed number (`MaxServers`, 4).
- **It has full control of the machine's Docker** through its socket. That's fine on a developer's machine only.
