# Ideas for later

Nothing here is decided or built. When work on one starts, give it its own design doc and take it off this list.

## Game mode modifiers

Options the host turns on in the lobby to change how a match plays, on top of any game mode. Several can be on at once.

- **Low gravity:** higher, slower jumps, and grenades that fly further.
- **No scope only:** the rifle can't zoom.
- Others to consider: headshots only, no shields, melee only, no grenades or unlimited ones, one round per magazine, faster movement, no motion tracker.

Worth knowing when starting:

- **Settings are global.** Tuning lives in `USweepSnipeSettings`, which is the same for every match. Modifiers belong to one match: the server should own them and replicate them on the game state, for clients to predict with. Changing the settings object would do neither.
- **Gravity is in two places.** Players, blood and corpses use the world's; grenades have their own (`GrenadeGravity`), which bots also aim their throws with. Bullets don't drop.
- **The lobby already has the pattern:** the host's bot setting goes through `ASweepSnipePlayerController::Server_SetBot` and is kept across a map change in the travel URL.
- **Bots must follow them too,** for example by not trying to scope.
- **Show them** in the lobby, so players know before they ready up.
