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
