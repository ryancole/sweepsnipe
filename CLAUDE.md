# CLAUDE.md

## Engine version

This is an **Unreal Engine 5.9.0** project. Prefer UE 5.9.0 conventions, APIs and features wherever they exist:

- Use current 5.9 systems over legacy or deprecated ones (e.g. Enhanced Input over the legacy input system, the latest recommended subsystems and plugins over older equivalents).
- Don't introduce APIs marked deprecated in 5.9. When touching code that uses them, migrate it if the change is small, or flag it.
- If unsure whether a feature or API exists or changed in 5.9, say so rather than guessing from older engine versions.
- Follow the Epic C++ coding standard (naming prefixes `U`/`A`/`F`/`E`/`I`/`T`, tabs, `UPROPERTY`/`UFUNCTION` reflection, `TObjectPtr` for UObject member pointers).

## Repository layout

- `src/` — the Unreal project (`.uproject`, `Source/`, `Content/`, `Config/`, `Plugins/`). All game code goes here.
- `scripts/` — helper scripts (launching the editor/game, building, packaging).
- `etc/` — non-game material (design docs, notes, reference art).

## Repo conventions

- Binary assets (`.uasset`, `.umap`, art, audio) are tracked with Git LFS; see `.gitattributes`.
- Generated folders (`Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/`) and project files (`.sln`) are ignored; never commit them.
