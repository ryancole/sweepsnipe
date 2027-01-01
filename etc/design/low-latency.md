# Low latency

NVIDIA Reflex, through the engine's own plugin. The game waits for the graphics card before it reads the mouse, rather than after, so what a frame shows is newer.

- **On by default.** *Settings* > *Graphics* > *NVIDIA Reflex* is Off, On or On + Boost. It's only there when the card and its driver have it, and never in the editor itself. It's kept in `UPlayerSettings`.
- **Boost isn't the default,** as it costs frames when the processor is the limit, and power.
- `FGraphicsSettings` applies it, through the engine's interfaces (`IMaxTickRateHandlerModule`, `ILatencyMarkerModule`). The plugin is only built for Windows and isn't in the server, so don't link to it.
- **The frame rate limit still works:** Reflex does the waiting for it.
- **Nothing for AMD or Intel cards:** the engine has no plugin of its own for theirs.

## What it does

Drydock at Ultra, 2560 x 1440, on an RTX 4090. Latency is from the start of a frame's simulation until the card has drawn it: not the mouse's own delay, nor the screen's.

| | Off | On | On + Boost |
|---|---|---|---|
| As players have it (the processor is the limit) | 17.5 ms, 169 fps | 16.6 ms, 169 fps | 12.4 ms, 150 fps |
| `r.ScreenPercentage 100` (the graphics card is) | 27.9 ms, 116 fps | 17.2 ms, 115 fps | 16.0 ms, 113 fps |

A slower card is more likely to be the limit, as in the second row. To measure again:

```powershell
.\scripts\benchmark.ps1 -Label reflex -Map Drydock -LowLatency On
```

The benchmark has Reflex off unless asked, so that its results compare with older ones.
