# Testing the packaged game

`scripts/test-package.ps1` says whether the game works as players get it. Run it before a release. `check.ps1` can't: it tests in the editor, which has every asset and plugin whether they're packaged or not.

```powershell
.\scripts\test-package.ps1               # Packages and builds what isn't from the code as it is now, then tests
.\scripts\test-package.ps1 -SkipPackage  # Tests what's there
```

It stops at the first thing that's wrong, and only returns 0 if everything was right. Windows of the game open meanwhile. What each part said is in `Saved/PackageTest`.

## The tests

| | Build | What has to happen |
|---|---|---|
| Boot | Development | The main menu comes up, with no crash, fatal error or ensure. Every map in the settings is in the game |
| Match | Development, and the server | From the menu, the game joins a server, gets ready, plays a duel against a bot until someone has won, goes back to the lobby and leaves. Then the server ends by itself, with status 0 |
| Shipping | Shipping | It opens a window, is still there and answering after 25 s, and closes with status 0 when asked |
| Crash | Shipping | It's crashed at the main menu, and its [report](crash-reports.md) arrives at a match service on this machine and names the line. It isn't sent to one with a certificate nobody trusts |
| Ensure | Development | An ensure doesn't stop the game, and isn't reported without asking |
| Server | The server | It's crashed once it's ready, and its report arrives and names the line |

**Shipping has no log or console,** so it's watched from outside. Crash shows that it gets to the main menu: that's where it's told to.

## How it works

- **Boot and Match run through Gauntlet,** the engine's tool for this, with its own `DefaultTest`. It starts the game, watches its log and looks for crashes and ensures. There's no C# of ours.
- **The game plays itself** with a `UGauntletTestController` in a module of its own, `SweepSnipeGauntlet`. It walks forward and shoots by pressing keys, and the bot is expected to win.
- **That module and the Gauntlet plugin are only in Development builds of the game.** `SweepSnipe.uproject` leaves them out of Shipping, and so of what players get.
- **The others don't use Gauntlet,** which can only tell how a game is from its log, and takes an ensure for a failure.
- **The same code:** `package.ps1` and `server/build.ps1` note an ID of `src/SweepSnipe` as it was, uncommitted changes too (`get-source-id.ps1`). The script refuses to test a game and a server that differ.
- **Nothing outside is touched.** The game runs with `-nosteam`, a folder of its own for its settings (`-UserDir`), and nobody at the match service's address. Crash reports go nowhere, or to the script's own service.

## Which server

The one in Docker, a Shipping build for Linux: it's what matches run on. An installed engine can't build a server for Windows, and the editor's binary would bring the editor's assets and a Development build's checks with it, and hide just what this should find.

## What it doesn't test

- **A Shipping game in a match.** It takes no address on its command line. So nobody has seen that by script, only its Development twin.
- **Hosting, join codes, [passes and encryption](match-service.md#accounts),** as the game joins by address and the server lets anyone in. Nor Steam.
- **Maps other than the one the match is on** (`-Map`, Drydock if not given), beyond being there.
- **How anything looks or sounds.**
- **The zip, and the build for Steam.** They have the same files as what's tested, but for `steam_appid.txt`.

## Breaking it on purpose

To see that it fails when it should, as tried on 1 January 2027:

| Broken | It says |
|---|---|
| `SWEEPSNIPE_TEST_CRASH=Start` in the environment, with `-SkipPackage` | `The boot test failed: ... Fatal error! ... EXCEPTION_ACCESS_VIOLATION`, and for Shipping, `The Shipping build ended by itself (exit code 3). It crashed: ...` |
| Drydock taken out of `MapsToCook` in `DefaultGame.ini` | `the map /Game/Maps/Drydock isn't in the game` |
| A server from other code | `These aren't from the same code` |

Errors in the game's log that aren't fatal are shown as a note, and don't fail the test: the engine has some of its own.

With everything to build, it took about 13 minutes on a developer's machine, and 2.5 with `-SkipPackage`.
