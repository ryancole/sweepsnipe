# Sweep Snipe: Game Premise and Core Mechanic

## Premise

- First-person shooter. The **only weapon is a sniper rifle**.
- Starts as a **1v1** sniper duel; other modes may come later.
- The defining feature is **sweep sniping**: dragging the reticle quickly across an enemy's head while firing should land the headshot, as it did in Halo 2/3.
- The game itself is original (its own name, characters, art, maps and audio). Only the *feel of the mechanic* is the reference.

Reference: https://halo.fandom.com/wiki/Face_painting

## The mechanic (from the technical handoff)

Also called swipe sniping, drag sniping, face painting or sweeping.

**What the player does**
1. Line the reticle up roughly at the target's head height (vertical alignment matters most).
2. Sweep the aim quickly, mostly horizontally, across the target.
3. Fire mid-sweep so the reticle's path crosses the head.

It works scoped and unscoped, and is strongest against moving, strafing or jumping targets.

**Why it worked**
Hit registration for precision weapons did not use only the exact aim at the trigger frame. It sampled the aim shortly **before and after** the shot and built a short detection line (or volume) between those samples in aim-space. Any hitbox that line crossed could count as a hit. Sweeping makes the line longer, so the head is far more likely to fall on it: a bigger hit window in both space and time. The system was meant to hide network latency and input delay; players turned it into an offensive technique.

**Additional notes from the wiki page**
- The model is two points: where the reticle was just before the shot and just after, joined by a **straight line**. Anything on that line is hit.
- It works best when the shooter **or the target** moves fast (e.g. a target dropping off a ledge). What matters is the target's motion relative to the reticle, not only the stick input.
- **Higher look sensitivity** spreads the two points further apart, so the line gets longer.
- **Circle-sweeping:** with the reticle near the head, spinning the stick in a quick, tight circle while firing. Best at very high sensitivity, and used against low- or no-shield targets.
- It applied to every precision weapon, not just the sniper.

**Contributing factors**
- Strong sniper aim assist (friction/magnetism) that interacted well with the sweep.
- Fairly forgiving head hitboxes, and a one-shot kill on a headshot.
- Online latency that made pure tracking less reliable.
- Mid-to-long range map design that rewarded precision engagements.

## How we intend to reproduce it (design notes, not final)

1. **Aim history.** Every frame, record the camera's view origin and aim direction with a timestamp in a short ring buffer (a few hundred ms).
2. **Shot window.** On fire, take the aim samples from `T - PreWindow` to `T + PostWindow` around the trigger time. The post-window means the shot resolves a few frames after the trigger, which should feel invisible to the player.
3. **Swept detection.** Treat consecutive samples as segments of the reticle's path. Test the path against hitboxes by:
   - running hitscan traces along interpolated directions between samples (spaced finely enough that a head can't slip between rays at max sweep speed), or
   - building a thin swept volume (triangle fan from the view origin) and intersecting it with hitboxes.
   - Decide between the **straight chord** (first sample to last, as the wiki describes it) and the **true path** through every sample. The chord is more faithful and makes circle-sweeps a gamble; the true path makes circle-sweeps reliable.
   - Test against the target's hitboxes **at each sample's time**, not frozen at trigger time, so a target falling or strafing through the reticle counts the same as the reticle moving across it.
4. **Hit choice.** If the path crosses several hitboxes, prefer the **head**; otherwise use the hitbox closest to the aim at trigger time. The shot is still blocked by world geometry along the ray that would hit.
5. **Aim assist.** Optional rifle-specific friction (aim slowdown) and magnetism near heads, tuned so a sweep *passes through* the head instead of sticking to it.
6. **Networking.** The server re-runs the swept test against hitboxes rewound to the shooter's view time (lag compensation), so the sweep feels the same online as offline.
7. **Tuning.** Expose window lengths, sample spacing, head-priority rules and assist strength through C++ settings (`UDeveloperSettings` / config `.ini`) for fast iteration, plus a debug view that draws the swept path and hitbox hits.

## Open questions

- Input: gamepad first (where the sweep feel comes from), mouse, or both with separate tuning?
- Exact pre/post window lengths, and whether the window should scale with sweep speed.
- Straight chord or true sampled path? (Decides whether circle-sweeping works.)
- How high look sensitivity can go, since it directly lengthens the sweep.
- Should a sweep be able to hit a body when it misses the head, or only the head?
- Multiplayer model: listen server or dedicated server for the 1v1?
