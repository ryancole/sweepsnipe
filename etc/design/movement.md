# Movement

Players have weight: on the ground nobody starts, stops or turns round at once. A strafe is a commitment, which makes targets easier to read and rewards timing a sweep. Halo 3 had it; as with sweep sniping, only the feel is borrowed.

## Rules

- **One acceleration does everything.** Velocity heads for the one the keys ask for by at most 9.6 wu/s² (29 m/s²), whether that's to start, stop, turn or go back the other way. There's no friction.
- **Crouched it's half that,** 4.8 wu/s². Crouching at a run brakes as hard as standing until down to a crouched walk, so it isn't a slide.
- **The air is the engine's:** hardly any steering, and a jump keeps its speed.
- **Faster than a run, the engine's friction takes the excess,** so landing from a vent's throw isn't a long slide.
- **A lunge slides on by 25 cm at most,** or it'd end in or past its target.

| | Now | The engine's own |
|---|---|---|
| Up to a run (600 cm/s) | 0.21 s | 0.29 s |
| Stopping from one | 0.21 s, 62 cm | 0.11 s, 24 cm |
| Strafing one way to the other | 0.41 s | 0.40 s |

Run and crouch speeds, the jump and gravity are the engine's. Only one direction's speed differs in Halo 3, forward (2.25 wu/s against 2.0). Ours are all 1.97.

## Where the numbers come from

Two modding projects report 9.6 from Halo 3's own files, and one of them 4.8 crouched: [mjolnir-core #656](https://github.com/devnull9090/mjolnir-core/issues/656) and [chupathingyce #4683](https://github.com/ChupathingyCE/chupathingyce/pull/4683). We haven't read the files ourselves. Nor did we find how the game applies them: that stopping takes as long as starting is an assumption. Tune by play. Lower is heavier: at 7, a reversal takes 0.56 s.

Its jump (3.08 wu/s) goes with a stronger gravity than ours, and would be several times as high as ours is. Don't take it without going over every map.

## How it works

- `USweepSnipeMovementComponent::CalcVelocity` does it. The numbers are in `USweepSnipeSettings`, category *Movement*. Client and server run the same moves with the same numbers, so nothing more is sent, but both need the same build.
- **Practice dummies move the same way.**
- **Bots** ask for less speed while their momentum would carry them off an edge or into a wall (`ASweepSnipeBotController::ShedDrift`).
- **To compare with the engine's own:** `ss.StockMovement` in the console switches back and forth, for everyone, where the match runs. From a client, `ServerExec ss.StockMovement`. Not in shipping builds.
