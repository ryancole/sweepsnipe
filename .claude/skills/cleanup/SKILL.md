---
name: cleanup
description: Free disk space by deleting this repository's stale Docker images, Docker build cache, packaging output, old logs and other build leftovers. Use when asked to clean up the workspace, delete build artifacts or old images, or when the disk is filling up. Not for tidying code or Git branches.
---

# Cleaning up the workspace

`scripts/cleanup.ps1` does the deleting. Its comment help says exactly what goes and what stays. Don't delete by hand, or with `docker system prune`, `docker image prune`, `docker builder prune` or `git clean`: this machine's Docker has other projects' things, and Git ignores files that can't be made again.

## 1. Look first

```powershell
.\scripts\cleanup.ps1 -WhatIf
```

If a build, packaging or server image build is running, wait for it.

## 2. Clean up

```powershell
.\scripts\cleanup.ps1
```

Asking for a cleanup is approval for this. Everything it deletes can be made again, and the editor and running matches can stay open. Afterwards the next packaging run and server image build start from nothing, so they take longer.

Only use `-All` if the user asks for everything, or agrees to it when you offer: it also deletes the editor's build (about 5 GB) and Visual Studio's cache (about 2 GB), so everything must be compiled again before the game or editor starts. The editor, game and Visual Studio must be closed for it. The editor may hold unsaved work, so check before closing it.

## 3. Report

Compare drive space or `docker system df` from before and after. Say what was freed, what couldn't be deleted, and whether anything big is left.

**Docker's space may not come back to Windows by itself.** Docker keeps everything in one virtual disk file (`docker_data.vhdx`), which can stay as large as it ever was. The freed space is still reused by Docker. Shrinking the file means stopping Docker and WSL, so leave that to the user.

## Never delete without asking

- `ghcr.io/epicgames/unreal-engine`: about 86 GB, but every server image build needs it, and downloading it again takes long and needs a login.
- Images, containers and volumes that aren't named `sweepsnipe-...`: they belong to other projects.
- The rest of `src/SweepSnipe/Saved/`: takes and mixes of sounds, screenshots, autosaves and editor settings. If it has grown large, list the folders and ask.
- `src/SweepSnipe/Content/Characters/` and `etc/art/soldier/Rig.fbx`: Git ignores them, but the game needs them (`scripts/restore-epic-content.ps1`).
- Unreal's shared cache in `%LOCALAPPDATA%\UnrealEngine`: other Unreal projects use it too.
