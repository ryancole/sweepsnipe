# Sweep Snipe: Game Premise and Core Mechanic

## Premise

- First-person shooter. **Everyone has a sniper rifle**, a few [sticky grenades](sticky-grenades.md) and a [melee](melee.md) attack. The only other gun is a [rocket launcher](rocket-launcher.md), one to a map.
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
| Reload time | **2.5 s** | Our choice: long enough that emptying the magazine carelessly costs you. The reload animation stretches to fit: bolt back by 0.5 s, magazine swapped by 1.5 s, bolt home by 1.9 s, then it settles |
| Zoom levels | **2: 4x and 9x** | Halopedia, Halo 3 |
| Projectile speed | **1200 wu/s** | Halopedia, Halo 3 |
| Hitscan range | **80 wu** (~244 m) | Halopedia, Halo 3 (Editing Kit) |
| Max range | **500 wu** (~1.5 km) | Halopedia, Halo 3 |
| Recoil | 0.5° per shot | Halopedia, Halo 3 |
| Spread | **0.5° unscoped, 0° scoped** | Halopedia, Halo 3 |

- **Unscoped has a small spread, as in Halo 3:** each unscoped shot leaves up to 0.5° off the aim direction; scoped shots go exactly where you aim. Spread applies to the aim used for the shot, so the hitscan sweep still runs between the two (spread-adjusted) tick aims.
- **Reference damage figures** (not yet used): Halopedia lists **80 damage** per shot, **0.5x against shields**, headshot-capable. With the 70 shield / 45 health defaults, that wouldn't give Halo 3's well-known two-body-shot kill, so either the maximums or this figure is off. Until it's resolved, the tuning target stays: **headshot kills, two body shots kill a full-shield player**.
- **Hitscan range: 80 wu.** Within it the shot is instant (and sweeps); beyond it the bullet is a projectile. See "Our model" below.
- **Pulling the trigger on an empty magazine reloads,** as does the reload key at any time. With no reserve left it only clicks. Others hear a reload from about as far as footsteps (about 25 m), so it can be punished up close.
- **The bolt cycles by itself after each shot,** 0.3 s later, in both first and third person. In first person the rifle leans briefly to show it; the aim doesn't move.
- **Shots tell how far off they were.** The report is full within 10 m, then gets steadily quieter and duller: 6 dB at 60 m, 12 dB at the far end of Drydock, 20 dB at that of Farfield, where it can still be heard. A bullet passing within 2.5 m of your head also cracks right there, however far away the shooter is.
- **Spent casings:** every shot throws a brass casing out of the ejection port on the rifle's right as the bolt cycles (0.3 s after the shot). It tumbles, clinks as it bounces (heard only close by) and lies on the ground for a while. Purely cosmetic: each client simulates its own, and it never touches players, bullets or grenades.
- **Bullet marks:** a bullet leaves a hole where it hits or bounces off a wall or the ground, whoever fired it. Marks stay until there are 200, then the newest replaces the oldest. Purely cosmetic: each client draws its own, and players, corpses, casings and grenades never show them.

## First-person body

**Looking down shows your own legs and body**, as in Halo. It's an iconic feature, not optional polish.

- The local player sees their **full body from the neck down**: legs, feet and torso move with the same walk, strafe, jump and crouch animations other players see.
- The head (and anything that would clip the camera) is hidden for the owning player only.
- Arms and rifle stay in their usual first-person view position, and should line up with the body well enough that looking down doesn't show a gap or a second pair of arms.
- Prefer UE 5.9's built-in first-person rendering support (first-person primitives with their own field of view, and a world-space body for the owner) over a hand-rolled setup. Confirm the exact 5.9 API before building it.
- The body is cosmetic for the owner. Hit detection uses the damage sections, never the first-person mesh.
- **The damage sections follow the body others see, on the server too:** crouching, reloading and running all move them. Crouched, the top of the head stays at 115 cm whether still or moving (180 cm standing). The eye is 20 cm below that in both stances, so a player who can't see over cover isn't showing their head above it. Crouching in the air leaves the eye and the head where they are and brings the feet up 65 cm, so a player who jumps and crouches gets onto things that much higher. The legs tuck up under the hips, thighs a little above level and shins hanging (`TuckedFoot` and `TuckedKnee` in `BodyMeshComponent.cpp`), and their hitboxes with them. Under a ceiling too low for that, the eye and the body (with its hitboxes) both duck.
- **The rifle kicks as it fires** (`Player/RecoilAnimation`): hard back with the muzzle rising, then pushed home and still in under half a second, before the next shot. The arms give with it, and others see the shoulder driven back about 5 cm with the stock. It's only for show: the aim moves by the recoil below and nothing else, and the head others shoot at stays put.
- **Others see who is scoped:** out of the scope the body carries the rifle at the chest (`RifleCarryOffset`), standing or running, and zooming in brings it up to the eye in 0.2 s (`RaiseSeconds`). The launcher is always at the shoulder. The head is upright until then, and bends to the scope as the rifle comes up, without making the player any taller or shorter. The arm and head hitboxes follow, on the server too.
- **Others see where a player aims:** the body points the rifle along the player's look, up and down, in every stance, carried or at the eye. Scoped, its stock is against the right shoulder, running included (the chest turns to stand behind it). The head turns with it, up to 50°, so the arm and head hitboxes move with the aim.
- **Turning on the spot, the feet stay planted and the torso leads** (`Player/TurnInPlace`): once the chest is 40° round from them, sooner in a fast turn, the feet step after it one at a time, and they settle back into the stance when the turn stops. The leg hitboxes follow, on the server too; the head doesn't move by it. These steps are silent, so looking around doesn't give a player away. Nothing is replicated: each machine works the steps out from the body's heading.
- **Jumping and landing, the body eases into the falling pose and out of it** (`Player/AirTransition`), in about a quarter of a second each. Landing, the feet are down within 0.06 s and the knees give, sinking the hips by about 5 cm, more after a longer fall. The view doesn't move, and the head only eases between where the two animations have it, so neither spoils anyone's aim. Crouched, there's none of this: crouching in the air moves the legs its own way.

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
- **Damage sections.** Characters have separate collision regions (head, torso, shoulders, arms, legs, feet), fitted to the soldier's armor: the model comes first, and the regions follow it. The bullet only hits a region it actually intersects, so near-misses (fingers, helmet edge) miss cleanly.
- **Headshots** are a property of the head section (instant kill), not a priority rule.
- **Host-authoritative with lag compensation.** The shooter predicts the shot locally; the host rewinds targets to the shooter's view (up to ~300 ms) and validates. Disagreements cause "bloodshots": blood shown, no damage.
- **Tick rate matters.** The original simulation ran at **30 Hz**. When the remaster moved to 60 Hz, the first-tick behavior of projectiles changed and hit registration felt worse.
- Bullets could **ricochet**.

Caveat: Halo 3's internals aren't public. These handoffs are second-hand and hedge, and their sources haven't been checked.

## Our model: sweep sniping emerges from the simulation tick

There is **no dedicated sweep-sniping code**. Sweeping falls out of how a fixed-rate simulation steps a projectile forward:

- The weapon simulation reads the player's aim **once per tick**.
- When a bullet is fired, its **hitscan segment** (the first stretch of travel, out to the weapon's *hitscan range*) resolves instantly and covers the area between **last tick's aim** and **this tick's aim**. That area is the "detection line" the research describes: one tick long in time, as wide as the aim moved during that tick, as deep as the hitscan range.
- So the **tick rate sets the sweep window** (about 33 ms at 30 Hz). Faster sweeps or higher sensitivity widen the area. A faster tick rate shrinks it, which matches why sweeping felt worse at 60 Hz.

**Hitscan range** is a per-weapon value from Halo 3's own weapon data (via Halopedia, citing the Halo 3 Editing Kit): **80 wu** for the sniper (projectile speed 1200 wu/s) and 12 wu for the magnum (180 wu/s). Both equal exactly **two ticks of travel at 30 Hz**, so it reads as: within that distance the shot is instant, beyond it the bullet is a real projectile. That fits Bungie's "technically no hitscan weapons".

This is our inference from all the research, not a confirmed description of Halo 3. It explains every observation we have: the before-and-after aim line, target motion mattering as much as aim motion, higher sensitivity helping, and the 30 vs 60 Hz difference.

## How we intend to build it (design notes, not final)

1. **Fixed weapon simulation.** Weapons and projectiles run on a fixed simulation step, **30 Hz by default and set in config**, independent of rendering frame rate. Each tick records the shooter's view origin and aim direction.
2. **Firing.** A trigger press is handled on the next simulation tick. The bullet spawns at the muzzle/view origin.
3. **Hitscan segment: the sweep.** On the firing tick, the bullet instantly sweeps the surface between the previous tick's aim ray and the current tick's aim ray, out to the rifle's **hitscan range** (default **80 wu ≈ 244 m**, config). It tests that surface against world geometry and damage sections, with targets at their positions for that tick.
4. **Projectile beyond hitscan range.** If nothing was hit, the bullet continues from the end of the hitscan segment as a real projectile along the current aim at 1200 wu/s, with continuous collision against world and damage sections each tick, out to max range (500 wu).
5. **Ricochet (in from the start).** When the bullet hits world geometry at a shallow enough angle, it bounces instead of stopping. Grazing-angle threshold, maximum bounces and speed kept per bounce are config values. A bounced bullet is an ordinary projectile: it doesn't sweep again or get a new hitscan segment.
6. **Hit resolution is geometric.** Whatever the bullet reaches **first** (nearest the shooter along its travel) is the hit. No head-first priority list; a head hit kills because of what the head section does.
7. **Penetration through unshielded players.** If the player hit has **no shield left** at the moment of impact, the bullet deals its damage and **keeps going** along its path, so one shot can kill several players (multi-kills). A player with any shield left **stops** the bullet, even if the hit kills them (e.g. a headshot through shields). Each player can be hit at most once per bullet. Defaults: no damage lost per penetration and no limit on players passed through; both are config values. A bullet that has penetrated can still ricochet.
8. **Damage by section only:** **head = kill**, **body = damage**, **limbs = less damage**. Sweeping only decides *what* the bullet reaches, never how much damage it does.
9. **Networking: dedicated server from day one.** No player ever hosts; every match, including local testing, runs on a **dedicated server** that is the sole authority (unlike Halo 3's player-hosted games, which gave the host an advantage). The client shows the shot itself (muzzle flash, tracer) immediately; the server re-runs the same ticks with targets rewound to the shooter's view and decides the hit. The game has no match rules or bots in it at all: they're in the `SweepSnipeMatch` module, which only the server and the editor build. *Host a game* asks the [match service](match-service.md) for a server. The launcher's 5.9 engine can't build the `SweepSnipeServer` target, so `scripts/server/build.ps1` builds it in Epic's engine container (see the README).
10. **Hit feedback waits for the server.** Blood, hit markers and kill feedback only play once the server confirms the hit, so there are no "bloodshots". Anything that does damage draws blood (`Effects/Blood`), even if the shield takes it all: a puff of mist and drops that mostly carry on the way the hit was going, some staining the walls and ground they land on. Online this adds roughly one round trip of delay to hit feedback.
11. **Bullet speed.** Taken from Halo 3's figure and kept configurable: speed is set in **Halo world units per second** (default **1200 wu/s**, Halopedia's Halo 3 figure), converted with a configurable **centimetres per world unit** (default **304.8 cm**, i.e. 1 wu = 10 ft). That's about **3,660 m/s**, so one 30 Hz tick of projectile travel is about **122 m** (40 wu).
12. **Tuning and debugging.** Tick rate, bullet speed and unit scale, ricochet and penetration settings, damage-section sizes and damage values live in C++ settings (`UDeveloperSettings` / config `.ini`). A debug view draws each shot's hitscan sweep surface, its later path and what it hit.

Consequence worth watching: the sweep only covers the **hitscan segment**. Targets further than the hitscan range (about 244 m by default) get no sweep help and must be hit by the projectile directly. The hitscan range decides where that cutoff falls.

## Decisions

| Question | Decision |
|---|---|
| Input tuned first | **Mouse first**; gamepad later with its own tuning. |
| Sweep mechanism | **Emerges from a fixed simulation tick**: a shot's instant hitscan segment sweeps from last tick's aim to this tick's aim. No dedicated sweep logic. |
| Hitscan range | **As in Halo 3:** shots are instant out to the rifle's hitscan range (**80 wu**, config), then a real projectile. The sweep covers the hitscan segment. |
| Sweep window | **One simulation tick.** Tick rate defaults to **30 Hz** and is set in config; it's the main dial for the feel. |
| Sweep shape | **Straight** between the two tick aims (only two samples per tick, so circle-sweeps stay a gamble). |
| Bullet | **Instant within hitscan range, real projectile beyond it.** |
| Multiple sections crossed | **Geometric**: the first section the bullet reaches wins. No priority list. |
| Damage | By section only: **head kills**, **body damages**, **limbs do less**. |
| Shields | **Regenerating shield over health.** Damage drains shield, then health. |
| Headshot vs shields | **Kills through full shields.** |
| Regen trigger | **Time since last damage taken.** Firing doesn't reset it. |
| Health regen | **Yes**, on its own timer. |
| HUD | **Halo 3's layout** with our own art: shield top centre, grenades top left, rifle and ammo top right, server messages and who is talking bottom left, clock and scores bottom right. Of the vitals it shows **only the shield**; health is never shown. |
| Score screen | **Held on Tab**: everyone's kills, deaths, assists and KDA (kills + assists / 3 - deaths) this match, in a section per team: yours blue and always on top, others red. In a duel each player is a team. An assist is damage the victim hadn't fully recovered from when someone else (or their own doing) killed them. |
| Crosshair | **Turns red** when the aim is on an opponent in plain sight within hitscan range. |
| Regen values | **Config, defaulting to Halo 3's:** shield 5 s delay at 40 pts/s; health 10 s delay at 9 pts/s. Max shield/health also config (default 70/45). |
| Sensitivity | **No artificial cap.** One tick bounds how far a sweep can reach. |
| First-person body | **Legs and body visible when looking down**, head hidden for the owner. |
| Hosting | **Dedicated server from the start.** No player self-hosts, even in testing: the menu's *Host a game* has a [service](match-service.md) start a server. |
| Hit feedback | **Wait for the server** to confirm before showing blood or hit markers. No bloodshots. |
| Penetration | **Passes through players with no shield left**, enabling multi-kills. A shielded player stops the bullet. No damage loss or limit by default; both configurable. |
| Ricochet | **In from the start**, with configurable angle, bounce count and speed loss. |
| Rifle stats | **Halo 3's**, all configurable: 4-round magazine, 20 reserve, 0.7 s between shots, 4x/9x zoom. Reload time is 2.5 s, so firing freely has a cost. |
| Unscoped accuracy | **As in Halo 3:** 0.5° spread unscoped, 0° scoped. |
| Bullet speed | **Halo 3's figure**, configurable: default **1200 wu/s** at **304.8 cm per wu** (about 3,660 m/s). |
| Duel match | **First to N kills, without rounds.** Both players start at their own ends for a countdown (move, no firing). After that kills don't stop play: whoever died [respawns](spawning.md) 5 s later, away from their opponent and where they died. Two players who kill each other with crossed [melee](melee.md) blows both score. Initial values, configurable and to tune by play: first to 5, 3 s countdown, 8 s result. |

## Open questions

None right now.

## Sources

- Halo 3 magnum hitscan range (12 wu at 180 wu/s), corroborating the two-tick pattern: https://www.halopedia.org/H3:Magnum

- Halo 3 sniper stats (damage, speed, hitscan range, max range, fire recovery, spread, recoil, reserve ammo, zoom): https://www.halopedia.org/Sniper_Rifle_(gameplay) (Halo 3 section)
- Fire rate change from 0.5 s to 0.7 s (Jaime Griesemer, GDC 2010): https://gdcvault.com/play/1012211/contactUs and https://gamedeveloper.com/design/video-how-changing-i-halo-3-i-s-sniper-rifle-fire-rate-by-0-2-seconds-changed-the-game

- World unit scale (1 wu = 100 JMS units; HEK tutorial scale gives 1 wu ≈ 10 ft): https://c20.reclaimers.net/general/scale/ (the page notes the real-world size is "up to debate").
