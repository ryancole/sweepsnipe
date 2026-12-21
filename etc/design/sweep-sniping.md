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

## The rifle

Halo 3's sniper rifle numbers are the defaults; every value is config.

| Stat | Default | Source |
|---|---|---|
| Fire mode | Semi-automatic | Halopedia |
| Magazine | **4 rounds** | Halopedia (series-wide figure) |
| Reserve ammo (max) | **20 rounds** (5 magazines) | Halopedia, Halo 3 |
| Ammo at spawn | Full magazine + full reserve | Our choice; Halo 3's spawn ammo not found |
| Time between shots | **0.7 s** (~1.4 shots/s) | Halopedia, Halo 3; Bungie GDC talk (raised from 0.5 s during Halo 3's development) |
| Reload time | **Placeholder, tune by feel** | Not found in any source |
| Zoom levels | **2: 4x and 9x** | Halopedia, Halo 3 |
| Projectile speed | **1200 wu/s** | Halopedia, Halo 3 |
| Max range | **500 wu** (~1.5 km) | Halopedia, Halo 3 |
| Recoil | 0.5° per shot | Halopedia, Halo 3 |
| Spread | **0.5° unscoped, 0° scoped** | Halopedia, Halo 3 |

- **Unscoped has a small spread, as in Halo 3:** each unscoped shot leaves up to 0.5° off the aim direction; scoped shots go exactly where you aim. Spread applies to the aim used for the shot, so the first-tick sweep still runs between the two (spread-adjusted) tick aims.
- **Reference damage figures** (not yet used): Halopedia lists **80 damage** per shot, **0.5x against shields**, headshot-capable. With the 70 shield / 45 health defaults, that wouldn't give Halo 3's well-known two-body-shot kill, so either the maximums or this figure is off. Until it's resolved, the tuning target stays: **headshot kills, two body shots kill a full-shield player**.
- Halopedia also lists a **"hitscan range" of 80 wu** for the Halo 3 sniper. That suggests the first stretch of a shot behaves like an instant trace, which fits "technically no hitscan" if it's the first ticks of travel. Worth checking against our first-tick sweep before prototyping.

## First-person body

**Looking down shows your own legs and body**, as in Halo. It's an iconic feature, not optional polish.

- The local player sees their **full body from the neck down**: legs, feet and torso move with the same walk, strafe, jump and crouch animations other players see.
- The head (and anything that would clip the camera) is hidden for the owning player only.
- Arms and rifle stay in their usual first-person view position, and should line up with the body well enough that looking down doesn't show a gap or a second pair of arms.
- Prefer UE 5.9's built-in first-person rendering support (first-person primitives with their own field of view, and a world-space body for the owner) over a hand-rolled setup. Confirm the exact 5.9 API before building it.
- The body is cosmetic for the owner. Hit detection uses the damage sections, never the first-person mesh.

## Shields and health

Players have a **regenerating energy shield** over **health**, in the style of Halo 3.

- **Damage order:** damage drains the **shield first**, then **health**. A player dies when health reaches zero.
- **Headshots kill through shields.** A sniper headshot kills even at full shields, as the "head = kill" rule says.
- **Body and limb hits** take shield first, then health. Their damage values are config; a sensible starting point is that two body shots kill a fully shielded player.
- **Out of combat = no damage taken.** Shield and health each have their own **delay since last damage**. Firing your own rifle doesn't reset them; any damage taken resets both and interrupts any recharge in progress.
- **Regeneration values are config, defaulting to Halo 3's:**

  | | Delay after last damage | Rate |
  |---|---|---|
  | Shield | **5 s** | **40 points/s** |
  | Health | **10 s** | **9 points/s** |

- **Maximums are config too.** The rates assume Halo 3's point scale; the commonly cited maximums are **70 shield** and **45 health** (unverified), which would refill the shield in about 1.75 s and health in about 5 s. Body and limb damage values use the same point scale.
- Shield state, damage and regeneration run on the **server** and replicate to clients. The HUD shows **only the shield**, as in Halo 3: health is hidden from the player, though it still exists and regenerates underneath.

## Hit detection (from the hit detection handoffs)

- **No hitscan.** Every shot is a real projectile with travel time and continuous collision. The sniper round is very fast: it reaches typical fight ranges in **1–3 simulation ticks**, so it *feels* instant.
- **Damage sections.** Characters have separate collision regions (head, torso, arms, legs). The bullet only hits a region it actually intersects, so near-misses (fingers, helmet edge) miss cleanly.
- **Headshots** are a property of the head section (instant kill), not a priority rule.
- **Host-authoritative with lag compensation.** The shooter predicts the shot locally; the host rewinds targets to the shooter's view (up to ~300 ms) and validates. Disagreements cause "bloodshots": blood shown, no damage.
- **Tick rate matters.** The original simulation ran at **30 Hz**. When the remaster moved to 60 Hz, the first-tick behavior of projectiles changed and hit registration felt worse.
- Bullets could **ricochet**.

Caveat: Halo 3's internals aren't public. These handoffs are second-hand and hedge, and their sources haven't been checked.

## Our model: sweep sniping emerges from the simulation tick

There is **no dedicated sweep-sniping code**. Sweeping falls out of how a fixed-rate simulation steps a projectile forward:

- The weapon simulation reads the player's aim **once per tick**.
- A new bullet's **first tick** of travel covers the area between **last tick's aim** and **this tick's aim**. That area is the "detection line" the research describes: one tick long in time, as wide as the aim moved during that tick.
- So the **tick rate sets the sweep window** (about 33 ms at 30 Hz). Faster sweeps or higher sensitivity widen the area. A faster tick rate shrinks it, which matches why sweeping felt worse at 60 Hz.

This is our inference from all the research, not a confirmed description of Halo 3. It explains every observation we have: the before-and-after aim line, target motion mattering as much as aim motion, higher sensitivity helping, and the 30 vs 60 Hz difference.

## How we intend to build it (design notes, not final)

1. **Fixed weapon simulation.** Weapons and projectiles run on a fixed simulation step, **30 Hz by default and set in config**, independent of rendering frame rate. Each tick records the shooter's view origin and aim direction.
2. **Firing.** A trigger press is handled on the next simulation tick. The bullet spawns at the muzzle/view origin.
3. **First tick: the sweep.** During its first tick, the bullet sweeps the surface between the previous tick's aim ray and the current tick's aim ray, out to the distance it travels in one tick. It tests that surface against world geometry and damage sections, with targets at their positions for that tick.
4. **Later ticks.** If nothing was hit, the bullet carries on as an ordinary fast projectile along the current aim, with continuous collision against world and damage sections each tick.
5. **Ricochet (in from the start).** When the bullet hits world geometry at a shallow enough angle, it bounces instead of stopping. Grazing-angle threshold, maximum bounces and speed kept per bounce are config values. A bounced bullet is an ordinary projectile: it doesn't sweep again.
6. **Hit resolution is geometric.** Whatever the bullet reaches **first** (nearest the shooter along its travel) is the hit. No head-first priority list; a head hit kills because of what the head section does.
7. **Penetration through unshielded players.** If the player hit has **no shield left** at the moment of impact, the bullet deals its damage and **keeps going** along its path, so one shot can kill several players (multi-kills). A player with any shield left **stops** the bullet, even if the hit kills them (e.g. a headshot through shields). Each player can be hit at most once per bullet. Defaults: no damage lost per penetration and no limit on players passed through; both are config values. A bullet that has penetrated can still ricochet.
8. **Damage by section only:** **head = kill**, **body = damage**, **limbs = less damage**. Sweeping only decides *what* the bullet reaches, never how much damage it does.
9. **Networking: dedicated server from day one.** No player ever hosts; every match, including local testing, runs on a **dedicated server** that is the sole authority (unlike Halo 3's player-hosted games, which gave the host an advantage). The client shows the shot itself (muzzle flash, tracer) immediately; the server re-runs the same ticks with targets rewound to the shooter's view and decides the hit. This needs a `Server` build target, and building one has typically required a source-built engine rather than the launcher install; confirm what 5.9 needs before setting it up.
10. **Hit feedback waits for the server.** Blood, hit markers and kill feedback only play once the server confirms the hit, so there are no "bloodshots". Online this adds roughly one round trip of delay to hit feedback.
11. **Bullet speed.** Taken from Halo 3's figure and kept configurable: speed is set in **Halo world units per second** (default **1200 wu/s**, Halopedia's Halo 3 figure), converted with a configurable **centimetres per world unit** (default **304.8 cm**, i.e. 1 wu = 10 ft). That's about **3,660 m/s**, so at 30 Hz the first tick (the sweep) reaches about **122 m** (40 wu).
12. **Tuning and debugging.** Tick rate, bullet speed and unit scale, ricochet and penetration settings, damage-section sizes and damage values live in C++ settings (`UDeveloperSettings` / config `.ini`). A debug view draws each shot's first-tick sweep surface, its later path and what it hit.

Consequence worth watching: the sweep only covers the bullet's **first tick** of travel. A target further away than one tick's travel distance gets no sweep help. Bullet speed decides where that cutoff falls.

## Decisions

| Question | Decision |
|---|---|
| Input tuned first | **Mouse first**; gamepad later with its own tuning. |
| Sweep mechanism | **Emerges from a fixed simulation tick**: a bullet's first tick sweeps from last tick's aim to this tick's aim. No dedicated sweep logic. |
| Sweep window | **One simulation tick.** Tick rate defaults to **30 Hz** and is set in config; it's the main dial for the feel. |
| Sweep shape | **Straight** between the two tick aims (only two samples per tick, so circle-sweeps stay a gamble). |
| Bullet | **Real projectile**, no hitscan. Very fast: reaches typical fight ranges in 1–3 ticks. |
| Multiple sections crossed | **Geometric**: the first section the bullet reaches wins. No priority list. |
| Damage | By section only: **head kills**, **body damages**, **limbs do less**. |
| Shields | **Regenerating shield over health.** Damage drains shield, then health. |
| Headshot vs shields | **Kills through full shields.** |
| Regen trigger | **Time since last damage taken.** Firing doesn't reset it. |
| Health regen | **Yes**, on its own timer. |
| HUD | **Shield bar only.** Health is never shown. |
| Regen values | **Config, defaulting to Halo 3's:** shield 5 s delay at 40 pts/s; health 10 s delay at 9 pts/s. Max shield/health also config (default 70/45). |
| Sensitivity | **No artificial cap.** One tick bounds how far a sweep can reach. |
| First-person body | **Legs and body visible when looking down**, head hidden for the owner. |
| Hosting | **Dedicated server from the start.** No player self-hosts, even in testing. |
| Hit feedback | **Wait for the server** to confirm before showing blood or hit markers. No bloodshots. |
| Penetration | **Passes through players with no shield left**, enabling multi-kills. A shielded player stops the bullet. No damage loss or limit by default; both configurable. |
| Ricochet | **In from the start**, with configurable angle, bounce count and speed loss. |
| Rifle stats | **Halo 3's**, all configurable: 4-round magazine, 20 reserve, 0.7 s between shots, 4x/9x zoom. Reload time is a placeholder. |
| Unscoped accuracy | **As in Halo 3:** 0.5° spread unscoped, 0° scoped. |
| Bullet speed | **Halo 3's figure**, configurable: default **1200 wu/s** at **304.8 cm per wu** (about 3,660 m/s). |

## Open questions

None right now.

## Sources

- Halo 3 sniper stats (damage, speed, hitscan range, max range, fire recovery, spread, recoil, reserve ammo, zoom): https://www.halopedia.org/Sniper_Rifle_(gameplay) (Halo 3 section)
- Fire rate change from 0.5 s to 0.7 s (Jaime Griesemer, GDC 2010): https://gdcvault.com/play/1012211/contactUs and https://gamedeveloper.com/design/video-how-changing-i-halo-3-i-s-sniper-rifle-fire-rate-by-0-2-seconds-changed-the-game

- World unit scale (1 wu = 100 JMS units; HEK tutorial scale gives 1 wu ≈ 10 ft): https://c20.reclaimers.net/general/scale/ (the page notes the real-world size is "up to debate").
