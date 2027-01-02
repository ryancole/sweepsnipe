# CLAUDE.md

## The game

A first-person shooter where everyone has a sniper rifle, a few sticky grenades and a melee attack, and one rocket launcher lies on each map to fight over. Two teams of one to four players each play each other, humans or bots. The core mechanic is **sweep sniping**: dragging the reticle across a target's head while firing registers the hit. It isn't special-cased: on a fixed 30 Hz weapon simulation, each shot resolves instantly out to the rifle's hitscan range (80 wu, as in Halo 3), sweeping the area between last tick's aim and this tick's aim; beyond that it's a real, very fast projectile. Hits are geometric (first damage section reached wins). Players have a regenerating shield over health; it recharges after a delay with no damage taken, and a headshot kills through it. Bullets pass through players with no shield left, so one shot can kill several. Read [etc/design/sweep-sniping.md](etc/design/sweep-sniping.md) before working on aiming, firing, hit registration or aim assist, and [etc/design/sticky-grenades.md](etc/design/sticky-grenades.md) before working on grenades, and [etc/design/rocket-launcher.md](etc/design/rocket-launcher.md) before working on the rocket launcher, changing guns or pickups, and [etc/design/melee.md](etc/design/melee.md) before working on melee, and [etc/design/flinch.md](etc/design/flinch.md) before working on how players react to hits or on what hitboxes follow, and [etc/design/movement.md](etc/design/movement.md) before working on how players move, and [etc/design/knocking.md](etc/design/knocking.md) before working on how weapons on the ground move, and [etc/design/spawning.md](etc/design/spawning.md) before working on spawning, match flow or a map's spawn points, and [etc/design/ropeway.md](etc/design/ropeway.md) before working on the Ropeway map, cable cars or falling off a map, and [etc/design/spillway.md](etc/design/spillway.md) before working on the Spillway map or vents that throw players. Read [etc/design/teams.md](etc/design/teams.md) before working on teams, scoring or the lobby. Read [etc/design/low-latency.md](etc/design/low-latency.md) before working on NVIDIA Reflex or the delay between mouse and screen, and [etc/design/hdr.md](etc/design/hdr.md) before working on HDR. Every game mode supports bots, which are players like any other: read [etc/design/bots.md](etc/design/bots.md) before working on them or on game modes. Matches only run on dedicated servers: read [etc/design/match-service.md](etc/design/match-service.md) before working on hosting, joining or invites, and [etc/design/matchmaking.md](etc/design/matchmaking.md) before working on matchmaking or what a new map needs for it, and [etc/design/player-stats.md](etc/design/player-stats.md) before working on stats or the database, and [etc/design/replays.md](etc/design/replays.md) before working on replays or clips, and [etc/design/crash-reports.md](etc/design/crash-reports.md) before working on crash reports or symbols, and [etc/design/package-tests.md](etc/design/package-tests.md) before working on packaging, its tests or Gauntlet, and [etc/design/steam.md](etc/design/steam.md) before working on Steam, its app id or releasing builds. Players talk by proximity voice chat: read [etc/design/voice-chat.md](etc/design/voice-chat.md) before working on it. Sparks, shields and spray are Niagara effects made by a script: read [etc/design/effects.md](etc/design/effects.md) before working on particle effects. Maps say what they're made of, for what bullets do to them: read [etc/design/surfaces.md](etc/design/surfaces.md) before building a map or a prop, or working on impacts. Maps have ambience: read [etc/design/ambience.md](etc/design/ambience.md) before working on it, on music in matches or on a new map's sounds. Players can choose binaural sound for headphones: read [etc/design/binaural-audio.md](etc/design/binaural-audio.md) before working on it, on where sounds come from or on a new sound attenuation. MetaSounds are made by scripts: read [etc/design/metasounds.md](etc/design/metasounds.md) before working on one or on footsteps' sound. Players cry out when they die: read [etc/design/death-cries.md](etc/design/death-cries.md) before working on that, and [etc/design/corpses.md](etc/design/corpses.md) before working on the bodies they leave. An announcer names what a player just did: read [etc/design/announcer.md](etc/design/announcer.md) before working on it or on a game mode's kills.

The game is original: take only the mechanic's feel from Halo, never its names, characters, art, maps or audio.

## Engine version

This is an **Unreal Engine 5.9.0** project. Prefer UE 5.9.0 conventions, APIs and features wherever they exist:

- Use current 5.9 systems over legacy or deprecated ones (e.g. Enhanced Input over the legacy input system, the latest recommended subsystems and plugins over older equivalents).
- Don't introduce APIs marked deprecated in 5.9. When touching code that uses them, migrate it if the change is small, or flag it.
- If unsure whether a feature or API exists or changed in 5.9, say so rather than guessing from older engine versions.
- Follow the Epic C++ coding standard (naming prefixes `U`/`A`/`F`/`E`/`I`/`T`, tabs, `UPROPERTY`/`UFUNCTION` reflection, `TObjectPtr` for UObject member pointers).

## C++ only, no Blueprints

This project is written entirely by AI agents, so **all gameplay logic is C++**. Blueprint graphs are binary assets that agents can't read, diff or review.

- Don't create Blueprint classes or put logic in Blueprint graphs (including Level Blueprints and Widget Blueprint graphs).
- Implement everything in C++ under `src/SweepSnipe/Source/`: actors, components, game modes, UI (Slate/UMG in C++), input, AI, etc.
- Make behavior configurable through C++ (`UPROPERTY(EditAnywhere)`, config `.ini` files, `UDataAsset`/`UDeveloperSettings`) rather than through Blueprint subclasses.
- Non-logic content assets (meshes, textures, materials, sounds, maps) are fine; they just shouldn't contain scripted behavior.

## Menus

**Opening something never replaces the buttons that led to it.** They stay where they are, and the open one is marked. Every menu has the same places:

- **Top bar:** the logo, then the menu's title. In the main menu its sections take the title's place, *Matchmaking* and *Custom games*, and at the right are two more: the button with the player's name and rating, which leads to their profile, and the cog beside it, for the settings. All four are always there, and the open one is white.
- **Left column:** the buttons that open something, such as the open section's pages. They're cards (`EMenuButtonLook::Card`).
- **Right column:** what's open, on a panel (`MenuStyle::MakePanel`): whatever the player types, picks or reads there, and what can be done with it. Something in a list opens under its own row.
- **Bottom left:** the ways back and out, *Back* above *Quit* or *Leave to main menu*. *Back* and Escape do the same. *Back* is hidden when there's nothing to go back from, and keeps its place.

Both columns start at a fixed height (`MenuStyle::Top`), never centered, so that nothing moves when a page's content changes. `UI/MenuStyle` has the shared look: use its buttons, panels and sections rather than bare text over the level. The logo and the other pictures are in `Content/SweepSnipe/UI`, made by `scripts/art/make_menu_art.ps1` from `etc/art/logo`. **A new map needs one too,** `Map<Name>.png`, cut by that script from a screenshot of its lobby view.

## Repository layout

- `src/SweepSnipe/` — the Unreal project (`SweepSnipe.uproject`, `Source/`, `Content/`, `Config/`, `Plugins/`). Game code goes in three modules: `Source/SweepSnipe/` is what players get, and what the server shares with it; `Source/SweepSnipeMatch/` is what only the server does (match rules, scoring, spawning, bots) and isn't in the game; `Source/SweepSnipeGauntlet/` plays the packaged game for `scripts/test-package.ps1`, and is only in its Development builds. `SweepSnipe` must never depend on `SweepSnipeMatch`.
- `src/MatchService/` — the service that starts a dedicated server per match (C#, ASP.NET Core).
- `src/CrashReader/` — keeps builds' symbols and makes crash reports readable, for `scripts/package.ps1` and `scripts/read-crash.ps1` (C#).
- `src/PlayerDeletion/` — deletes a player's data, for `scripts/server/delete-player.ps1` (C#).
- `scripts/` — helper scripts (launching the editor/game, building, packaging).
- `etc/` — non-game material (design docs, notes, reference art).

## Repo conventions

- Epic's mannequin (`Content/Characters/Mannequins/`, `etc/art/soldier/Rig.fbx`) is ignored, as we may not publish it: `scripts/restore-epic-content.ps1` puts it there from the installed engine, and `scripts/epic-content.txt` lists what we use. Run it once in a new clone or worktree.
- Binary assets (`.uasset`, `.umap`, art, audio) are tracked with Git LFS; see `.gitattributes`.
- Generated folders (`Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/`) and project files (`.sln`) are ignored; never commit them. So are `Packaged/` and `Symbols/`, but don't delete `Symbols/`: see [crash reports](etc/design/crash-reports.md#symbols).
