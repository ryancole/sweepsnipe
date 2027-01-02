# Crash reports

When a player's game crashes, a window asks whether to send us a report. `scripts/read-crash.ps1` turns one into a call stack with functions and lines, of the exact build they had.

**Built in January 2027. Not on Azure yet:** until the match service is [deployed](azure-matches.md) with this, reports are refused (404) and stay on the player's machine.

## What happens

1. The game crashes. The engine writes a folder to `%LOCALAPPDATA%\SweepSnipe\Saved\Crashes`, and starts its crash client, `CrashReportClient.exe`, which is packaged with the game.
2. That shows what we'd get, and asks. If the player agrees, it sends the folder to the [match service](match-service.md): `POST /crashes`.
3. The service checks that it's a report, and stores it in Azure Blob Storage.
4. We read it: `.\scripts\read-crash.ps1 latest -Azure`.

```text
Error     Unhandled Exception: EXCEPTION_ACCESS_VIOLATION writing address 0x0000000000000003
Build     19d2fe3 (Shipping)
Call stack, innermost first:
  `anonymous namespace'::CrashOnPurpose  ...\Online\CrashReports.cpp:20
  FTimerManager::Tick
```

Only our own code has lines: Epic's installed engine has just names for its functions.

## Where the client sends them

`DataRouterUrl`, under `[CrashReportClient]` in `DefaultEngine.ini`. The game copies that section into each crash's folder, where the client reads it. A test checks that it's the same address as `MatchServiceUrl`.

- **Without an address it sends nothing, to anyone.** Tried with the setting empty and with it missing: the client's log says *DataRouter disabled*. Epic's own address is only built into the editor's client, `CrashReportClientEditor.exe`.
- **The editor's crashes still go to Epic,** as in any project: `DefaultEditor.ini` says so.
- **The client can't say who it is,** or send anything we add, so the service takes reports from anyone.
- **It doesn't check the service's certificate.** Epic's settings for it turn that off (`n.VerifyPeer=false`), and they're packed in with it. Someone between the player and us could read a report. Changing it means repacking the client's `.pak` after packaging, and trying that against the real service.

## Why our own service

Compared in January 2027 with Sentry and BugSplat, which take reports from the same client.

| | Our service | Sentry | BugSplat |
|---|---|---|---|
| Cost | Cents a month | Free for one person and 5,000 a month, then from $26 | Free for one person and 10,000 a month, then from $24 |
| Kept | 30 days, as we like | 30 days when free | 60 days when free |
| Symbols | Stay with us | Uploaded to them | Uploaded to them, in 10 GB when free |
| Privacy | Nobody new gets players' data, and [deleting it](player-stats.md#deleting-a-players-data) covers this | Another company to name in the privacy policy, and to ask for deletion | The same |
| Missing | Grouping the same crash, alerts, a website | | |

If there are ever too many to read one by one, changing is one address and uploading the symbols.

## Privacy

| Sent | Why |
|---|---|
| The error, the call stacks, and a minidump: the stacks of all threads and some memory they point to. That can hold names, chat and keys of the match | It's what tells us what happened |
| Steam ID (`SweepSnipe::NamePlayerInCrashReports`) | To find a player's reports when they ask us to delete them |
| Processor, graphics card, memory, Windows version, language | Many crashes only happen on some |
| The command line and folder names, which can have the Windows user name | The engine always sends them |
| IDs the engine makes of the machine, and an Epic account's if the Epic launcher has one. They're also in the address it sends to | The same. We don't use them, and the service doesn't log that address |
| What the player writes | |

- **No logs.** Shipping builds have none, and for others `bSendLogFile` is off.
- **The player is asked each time,** in a window that says all this (`CrashReportClientRichText`, at most 511 letters). Development builds are different: an ensure sends a report without asking, so tell whoever gets such a build.
- **Kept for 30 days.** The storage account deletes them (`resources.bicep`). The number is also in `Crashes.Kept` and in that window: change all three.
- **Deleting a player's data** deletes the reports with their Steam ID. One sent without Steam can't be found, and someone else's may have their name in its memory. Those go after the 30 days.
- **The player's own machine** keeps the folder until they delete it.

## What faces the internet

`POST /crashes` takes anything from anyone, so (`Program.cs`, `CrashReport`):

- **Size:** at most 8 MB as sent, and 32 MB unpacked. A real one is about 0.2 MB, and 1.2 MB unpacked.
- **Rate:** 10 an hour from one address, and 200 a day from everyone. Even if all were as large as allowed, that's 48 GB, about a dollar a month. Someone could use up a day's 200, and we'd miss that day's reports.
- **Two at a time,** each for a minute at most, as the service has half a GB of memory.
- **Only what reads as a report is kept.** It's stored as it came, under a name of ours. The Steam ID in it is only a claim.
- **Nothing in a report is trusted when read either.** `CrashReader` is our own code for the few things it needs, and never hands a minidump to Windows' debugger. Opening one in Visual Studio does, so do that only with one that looks real.

## Symbols

`package.ps1` keeps each build's `.pdb`, compressed, in `Symbols\<commit>\<build ID>`, about 108 MB. The ID is the one the linker gives a program and its symbols, and it's in every report. So a report can only be read with its own build's symbols, also if a commit was packaged twice.

- **Players never get them:** `package.ps1` stops if there's a `.pdb` in the game.
- **They're only on the machine that packaged the build,** and Git ignores them. `cleanup.ps1` leaves them alone. Without them, reports of that build can't be read, and building the commit again doesn't make the same ones. So back up those of every build players get, and delete those of builds nobody has.

## The Linux server

A server that crashes leaves no report: without a crash client in its image, the engine only prints `Signal 11 caught`. And its container is soon gone.

`build.ps1` already keeps its symbols, in `Symbols\<commit>\server`, as those can't be made later. What's missing:

1. The Linux crash client in the image (`-crashreporter` in the `Dockerfile`), allowed to send (`bAgreeToCrashUpload` in a `LinuxEngine.ini`).
2. The container has to live until it's sent, though the crashed server is its main process.
3. `CrashReader` must read what Linux writes, which has other symbols (ELF, not `.pdb`) and no build ID of the kind above.

## Trying it

Set the environment variable `SWEEPSNIPE_TEST_CRASH` to `Menu`, and the game crashes three seconds after the main menu opens. `Start` does so as it starts. Shipping builds have this too. No player sets that by accident, and it isn't on the command line because a link can start the game with one.

To send the report to this machine instead, in PowerShell 7:

1. Start the service with a folder for reports:
   `$env:Crashes__Folder = 'D:\crashes'; $env:ASPNETCORE_URLS = 'http://127.0.0.1:8099'; dotnet run --project src\MatchService --no-launch-profile`
2. Put `DataRouterUrl="http://127.0.0.1:8099/crashes"` under `[CrashReportClient]` in `D:\user\Saved\Config\Windows\Engine.ini`.
3. Start the packaged game with `-nosteam -UserDir=D:\user\`, which makes it use that folder instead of yours.
4. `.\scripts\read-crash.ps1 D:\crashes\<file>`

`run-service.ps1 -Stats` also takes reports, into its stand-in for the storage.

## The pieces

- `Online/CrashReports`, in the game: the Steam ID, and the crash for testing.
- `CrashReport` and `CrashStore`, in the match service.
- `src/CrashReader`: keeps symbols and reads reports, for `package.ps1` and `read-crash.ps1`.
- **Tests:** `CrashTests` in `MatchService.Tests`, and `SweepSnipe.Game.CrashReports`.

Not checked: Azure, a report with a Steam ID from a real game, and pressing the window's own *Send* buttons. The tries above sent without asking (`-unattended`).
