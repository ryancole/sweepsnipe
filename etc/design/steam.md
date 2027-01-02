# The game on Steam

**Prepared in December 2026, not on Steam yet.** The game still uses Valve's test app (480). How it gets its own app id, and how builds get to Steam. Nothing here has been tried against a real app: `upload-steam.ps1` has only run with a stand-in for `steamcmd`.

## The app id

It's set in one place: `SteamDevAppId` in `src/SweepSnipe/Config/DefaultEngine.ini`.

| Who | How it gets it |
|---|---|
| The game | From its config. Started by Steam, it gets the app id from Steam |
| `package.ps1`, `upload-steam.ps1`, `deploy.ps1`, `run-service.ps1` | `scripts/get-steam-app-id.ps1` reads the config |
| The match service | `Steam__AppId`, from the scripts. It picks Steam's address by it: the test app takes an ordinary Web API key, our own a publisher's |

### Changing it

1. Set `SteamDevAppId`, and commit.
2. In Steamworks, make a Web API key for the publisher (Users & Permissions, Manage Groups).
3. Build the server and run `deploy.ps1`. It sees that the key in the vault is for another app, and asks for the new one.
4. Upload the game.

- **Zips sent out before stop working** once the service is deployed: their tickets are for the test app. Matches in progress at that moment take nobody new, as [their keys](match-service.md#accounts) come from the Steam key.
- **Stats stay,** as Steam IDs don't depend on the app.
- **Only people who have the game can host or join** from then on.

## Starting outside Steam

A Shipping game that Steam didn't start asks Steam to start it, and ends (`Online/SteamLaunch`). Without that, Steam doesn't know which game it is, and nobody can play. The engine has this too, but takes the app id from a define that an installed engine can't be built with.

It does nothing with the test app, with `-nosteam`, or with `steam_appid.txt` beside the game. `package.ps1` puts that file in the zips it makes, and `package.ps1 -Steam` leaves it out.

## Uploading

```powershell
.\scripts\upload-steam.ps1 -Account <build account> -Branch testing
```

It packages the game, keeping its [symbols](crash-reports.md#symbols), writes Steam's build script to `Packaged/Steam/app_build.vdf` and runs Valve's `steamcmd`, which asks for the password itself the first time. `-WhatIf` uploads nothing.

- **Test it first:** `.\scripts\test-package.ps1` ([what that does](package-tests.md)).
- **The build's description is its commit.** Client and server must come from the same one, so it refuses to upload uncommitted changes. Deploy that commit's server at the same time as the build goes live.
- **It can't change the default branch,** which is what players get: Steam only allows that by hand, in Steamworks.
- **The depot** is taken to be the app id plus one. If Steamworks shows another, pass `-DepotId`.

### Once, in Steamworks

1. An account just for uploading, allowed only to edit the app's metadata and publish its changes.
2. A launch option: `SweepSnipe.exe`, Windows, 64-bit.
3. The Visual C++ redistributable, under the app's redistributables.
4. A beta branch, `testing`, with a password.
5. Publish these changes. Until then, they don't count.
