# sweep-snipe

An Unreal Engine 5.9.0 game.

## Layout

| Folder     | Purpose                                                                 |
|------------|-------------------------------------------------------------------------|
| `src/`     | The Unreal project lives in `src/SweepSnipe/` (`SweepSnipe.uproject`, `Source/`, `Content/`, `Config/`, `Plugins/`), and the service that starts dedicated servers in `src/MatchService/` |
| `scripts/` | Helper scripts (launch editor/game, build, package, etc.)              |
| `etc/`     | Non-game material: design docs, notes, reference art, marketing, tools config |

## Requirements

- Unreal Engine 5.9.0
- Visual Studio 2022 (or Rider) with the "Game development with C++" workload
- Git + [Git LFS](https://git-lfs.com) (binary assets are LFS-tracked; see `.gitattributes`)

## Getting started

```powershell
git lfs install
git lfs pull
.\scripts\restore-epic-content.ps1
```

The last one copies Epic's mannequin (skeleton, physics and animations) into the project from the engine on this machine, as we may not publish it. That needs the engine installed with *Templates and Feature Packs*.

Then open `src/SweepSnipe/SweepSnipe.uproject`, or right-click it and choose **Generate Visual Studio project files**.

## Dedicated server

Every match runs on a dedicated server; the game can't run one itself. The server is a Linux container that runs one match on UDP port 7777. Building it needs Docker, and access to Epic's engine image: link your GitHub account to your Epic one, then run `docker login ghcr.io` with a GitHub token (classic) that has the `read:packages` scope.

```powershell
.\scripts\server\build.ps1        # The server's image
.\scripts\server\run-service.ps1  # The match service, in Docker on this machine
```

With the service running, *Host a duel* in the game's menu starts a server for the match. See [etc/design/match-service.md](etc/design/match-service.md). It needs the .NET 11 SDK.

To put the match service on Azure, where it starts a server for each match:

```powershell
.\scripts\server\deploy.ps1 -Tag <tag> -Location <azure region>  # Prints the service's address
```

It creates the resource group `sweepsnipe-rg` from the Bicep templates in `scripts/server/azure/`, in the subscription `az account show` names, and asks for a Steam Web API key the first time. `-WhatIf` shows what it would change. It costs about $11 a month, plus about $0.05 an hour for each server while it runs. See [etc/design/azure-matches.md](etc/design/azure-matches.md). Clients must be built from the same commit as the server.

## Steam

`.\scripts\upload-steam.ps1` packages the game and uploads it to Steam, once it has its own app id. See [etc/design/steam.md](etc/design/steam.md).
