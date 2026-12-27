# sweep-snipe

An Unreal Engine 5.9.0 game.

## Layout

| Folder     | Purpose                                                                 |
|------------|-------------------------------------------------------------------------|
| `src/`     | The Unreal project lives in `src/SweepSnipe/` (`SweepSnipe.uproject`, `Source/`, `Content/`, `Config/`, `Plugins/`) |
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
```

Then open `src/SweepSnipe/SweepSnipe.uproject`, or right-click it and choose **Generate Visual Studio project files**.

## Dedicated server

The server is a Linux container that runs one match on UDP port 7777. Players join it by address, without Steam. Building it needs Docker, and access to Epic's engine image: link your GitHub account to your Epic one, then run `docker login ghcr.io` with a GitHub token (classic) that has the `read:packages` scope.

```powershell
.\scripts\server\build.ps1                                     # Prints the image's tag
.\scripts\server\deploy.ps1 -Tag <tag> -Location <azure region>  # Prints the address to join
```

`deploy.ps1` uses Azure Container Instances, which bills while the server runs; its help says how to stop it. Clients must be built from the same commit as the server.
