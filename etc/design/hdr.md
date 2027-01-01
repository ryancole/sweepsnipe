# HDR

On screens that have it, lamps, sparks, the sun and the glow of weapons can be brighter than white. It's the engine's own HDR output.

- **Off by default.** *Settings* > *Graphics* > *HDR* turns it on, at once and for good. The engine keeps it, in `GameUserSettings.ini` (`bUseHDRDisplayOutput`), and `FGraphicsSettings` is our end.
- **HDR has to be on in Windows too** (*Settings* > *System* > *Display*), or the row says *Not available*. Turning it on there counts without restarting the game.
- **If the game starts while it's off in Windows,** the engine forgets that the player had it on, and they have to turn it on again.
- **How bright is up to Windows.** The screen says how bright it gets. Ordinary white, which the HUD and the menus are drawn in, is as bright as *SDR content brightness* in Windows' HDR settings, so they're as bright as other programs.
- **Never in the editor itself,** whose own windows would change.

## Videos

HDR is off while a [video](replays.md#video) is made, and back on after. The pictures come from what the screen gets, and in HDR those are in other colors, which would look pale in an ordinary video. The screen may blink as it changes.

## Trying it

`-hdr` and `-nohdr` on the command line allow or forbid it. As the game starts, the log says `HDR output is supported on adapter ...` if there's a screen for it (`LogD3D12RHI`), and `HDR: on` when the player turns it on (`LogSweepSnipeGraphics`). A screenshot or a shared screen doesn't show what it looks like: only the screen itself does.

**By eye,** it looked good on a Dell AW3423DW (2027-01-01, one person).
