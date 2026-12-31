---
name: launch-game
description: Launch, check or stop Sweep Snipe on this machine for dev testing, by default with working local multiplayer: the match service, a current dedicated server and two clients at the main menu. Also a quick duel against a bot. Use when asked to launch, run, start, play, test or close the game locally. Not for packaging, deploying or releasing builds.
---

# Launching the game locally

`scripts/launch.ps1` does the launching, through the editor's binary. Its comment help lists every option.

## 1. Pick the mode

The default is **local multiplayer**, so that everything in the menu works: hosting, joining by code and finding a duel. Use it unless the user asks for something narrower.

| To test | Arguments | Match service |
|---|---|---|
| Local multiplayer (default) | `-Menu -Clients 2` | needed: do step 3 |
| Gameplay, alone | `-Duel -Map Drydock -Bots 1` (`-BotDifficulty Easy\|Normal\|Hard`) | no |
| Two players, skipping the menu | `-Duel -Map Drydock` | no |

The last two run the server from the editor's build, on the map named with `-Map`, which they need: `Drydock`, `Farfield`, `Ropeway` or `Spillway`. From Git Bash, set `MSYS_NO_PATHCONV=1` before passing the engine a `/Game/...` path, or it becomes a Windows one. Any duel starts once everyone is ready in the lobby (Enter).

## 2. Check the build

Run from the repository's root:

```powershell
$Dll = Get-ChildItem src\SweepSnipe\Binaries\Win64\UnrealEditor-SweepSnipe*.dll -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1
Get-ChildItem src\SweepSnipe\Source -Recurse -File -Include *.cpp, *.h, *.cs | Where-Object { -not $Dll -or $_.LastWriteTime -gt $Dll.LastWriteTime } | Select-Object -ExpandProperty FullName
Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe'" | Select-Object ProcessId, @{ n = 'Kind'; e = { if ($_.CommandLine -match ' -server\b') { 'server' } elseif ($_.CommandLine -match ' -game\b') { 'client' } else { 'editor' } } }
```

- No files listed: the build is current, so launch without `-Build`. The editor can stay open.
- Files listed: add `-Build`. The editor and any running game must be closed first. The editor may hold unsaved work, so check for it, and ask before closing the editor unless the user already allows that.
- A server already running holds port 7777. Reuse it, stop it if you started it, or pass another `-Port`.

## 3. Start the match service (local multiplayer)

Run this way, the game asks `http://127.0.0.1:8080`, not the service on Azure. The service starts each match's server from the Docker image `sweepsnipe-server:latest`, a separate build from the one in step 2. **Clients and servers must be built from the same code**, so check the image, every time:

```powershell
docker version --format '{{.Server.Version}}'
$Created = docker image inspect sweepsnipe-server:latest --format '{{.Created}}'
$Image = if ($Created) { ([datetimeoffset] $Created).LocalDateTime }
"Image: $Image"
Get-ChildItem src\SweepSnipe\Source, src\SweepSnipe\Config, src\SweepSnipe\Content, src\SweepSnipe\SweepSnipe.uproject, scripts\server\entrypoint.sh, scripts\server\Dockerfile -Recurse -File | Where-Object { -not $Image -or $_.LastWriteTime -gt $Image } | Select-Object -ExpandProperty FullName
```

1. **Docker doesn't answer:** ask the user to start Docker Desktop.
2. **Files listed, or no image:** run `.\scripts\server\build.ps1` in the background. It takes a while, so tell the user. Skip it only if every file listed is one the server doesn't use, such as a sound or menu art.
3. **Start the service**, which also rebuilds it from the current code and replaces one that's running:

```powershell
.\scripts\server\run-service.ps1
```

4. **Check it:** `Invoke-RestMethod http://127.0.0.1:8080/health` says `ok`.

New matches use the new image without restarting the service. Matches already running keep the old one.

Everyone is let in and nothing is recorded, so *Profile* stays empty. For stats, `run-service.ps1` takes `-Stats`, a local SQL Server and a Steam Web API key, which the user enters: see `etc/design/player-stats.md`.

Don't point a dev client at Azure with `-MatchService` unless the user asks.

## 4. Launch

The script waits for Enter, then stops everything it started, so run it where the user can reach it: a tab in their terminal panel (`run_in_terminal`) if you have that tool.

```powershell
.\scripts\launch.ps1 -Menu -Clients 2
```

Without that tool, run it in the background. With no console to read from, the script may exit with an error at the prompt, but the game keeps running.

## 5. Confirm it's running

Logs are in `src/SweepSnipe/Saved/Logs/`: `Client1.log`, `Client2.log`, and `Server.log` unless the match service runs the server. Check that they're from this launch, then look for:

- `Bringing World /Game/Maps/<map>` in the client's log: it's in the map, or at the menu. Allow about 10 seconds, or longer after a build.
- `Fatal` or `Error:` in any of them.

Then tell the user what's running and how to stop it. For local multiplayer, also how to get both windows into one match: *Custom games* > *Host a game* in one and type its code under *Custom games* > *Join a game* in the other, or *Matchmaking* > *Find a match* in both. Leave the playing to them.

If a match won't start or a client is dropped, look at `docker logs sweepsnipe-match-service`, and at `docker ps` and `docker logs` for the match's own container.

## Stopping

Enter in the script's tab stops everything it started, and so does closing the tab (`stop_terminal_tab` with `close: true`). Check with the list from step 2, and stop by id anything you started that's left.

If you started the match service, stop it with `docker rm -f sweepsnipe-match-service` (with `-Stats` also `sweepsnipe-storage`, which keeps replays in a volume). Match servers run in containers of their own, which end by themselves after two minutes with nobody connected.

Never stop the process listed as `editor` as part of this: it's the user's Unreal Editor, with the same process name.
