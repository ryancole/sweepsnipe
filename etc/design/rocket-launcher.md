# Rocket Launcher

A power weapon found on the map: slow rockets you can see coming, and explosions that kill whoever they land near, their shooter included. It plays like Halo 3's; as with sweep sniping, only the feel is borrowed. Every number is config (`USweepSnipeSettings`, category *Rocket Launcher*).

## Rules

- **Nobody spawns with one.** Each map has one, always in the same place. Walk over it to take it. It comes back 120 s after it's taken, and for each new match of a duel.
- **Fetching it is a risk.** See [Where it lies](#where-it-lies).
- **Four rockets with it, eight at most:** two in the tubes, up to six spare. Walking over another adds its rockets.
- **Q or the mouse wheel changes guns.** Taking a launcher doesn't put it in your hands. Changing takes 0.6 s, leaves the scope and gives up on a reload; no firing, throwing or melee meanwhile.
- **The gun not in your hands is on your back,** where everyone sees it, so they know who has the launcher.
- **One rocket per trigger pull, 0.8 s apart.** The pair of tubes turns to bring up the second. No spread: it goes exactly where the reticle is. **2x zoom.**
- **Both tubes are replaced at once, in 3.5 s.** Pulling the trigger on empty tubes does it, as does the reload key.
- **The last rocket gone, it's thrown away** and the rifle comes back out.
- **Whoever dies with one drops it,** in their hands or not, with the rockets left. It falls where they died and lies there 30 s for anyone to take.
- **It can be knocked about** by shots, explosions and melee: see [knocking.md](knocking.md).

## Where it lies

In the middle, as far from one player's end as from the other's, never near where anyone spawns, and where whoever goes for it can be seen from as much of the map as possible:

| Map | Place | Seen from | Nearest spawn |
|---|---|---|---|
| Drydock | In the slip, under the keel | 34% of the places one can stand | 30 m |
| Farfield | In the cabin half-way along the bridge | 41% | 44 m |
| Ropeway | On the Stack, the rock in the middle of the chasm | 32% | 25 m |
| Spillway | On the intake tower's roof, which only the vents reach | 43%, for the head of someone standing there; 8% for the launcher itself | 26 m |

Other places tried were seen from less: 14 to 32% on Drydock, 15 to 38% on Farfield, where the bottom of the dish has 22%, and 14 to 30% on Ropeway. A new map gets one, chosen the same way. A much bigger one, for teams, could have two, both contested.

## The rocket

- **Unguided.** It leaves at 7 wu/s (21 m/s) and speeds up to 16 wu/s (49 m/s) within a second. It drops about 3 m over the first 100 m, and explodes after 175 wu (533 m) if it hasn't hit anything.
- **It explodes on whatever it touches.** The touch itself does no damage.
- **240 damage in the middle, falling evenly to 80 at the edge, 1.7 wu (5.2 m) out,** and nothing beyond. A full player has 115, so within 4 m it kills through a full shield. Aim at the feet.
- **It hurts the shooter just as much.** Taking your opponent with you scores, as with a grenade.
- **Cover protects,** as from a grenade.
- **A bullet sets it off.** The rifle's sweep covers a rocket as it does a player, and the shot is rewound to what the shooter saw. The bullet carries on. A kill still belongs to whoever fired the rocket.
- **Another explosion knocks it off course,** a grenade's or a rocket's. Its motor goes out, it tumbles and falls, and it explodes on the next thing it touches, which may be its shooter.

The fire interval, magazine, speeds, range, zoom and damage come from the brief for this feature (second-hand Halo 3 figures, not checked). It gave none for the blast radius, acceleration, reload, drop, changing guns or how often a launcher comes back: those are initial values, to tune by play.

## Differences from Halo 3

- **The rifle is always carried.** A launcher is an extra, not one of two slots.
- **Melee is the same with either gun.** Halo's is slower with a launcher.
- **No vehicles,** because the game has none.

## How it works

- `Combat/RocketMath` is the pure part: one tick of flight, being knocked, damage by distance. `Combat/Explosion` is what it shares with the grenade: who is hurt, and what cover does.
- `UGunComponent` is what the two guns share: magazine, reserve, reload, zoom and the trigger, on the 30 Hz simulation. `USniperRifleComponent` and `URocketLauncherComponent` add how they fire. `UWeaponSlotsComponent` says which is in the hands; the owner's change starts with the key and the server checks it.
- `ARocket` is the replicated rocket, built like the grenade: the server decides everything that happens to it and says so only then, and clients fly the same steps in between. **Players are hit where they are, not rewound:** the shooter sees rocket and target equally late, so what they see meet, meets.
- **The rocket appears a round trip after the trigger.** The flash, sound and kick are at once, and the rocket then comes out of the smoke. It flies from the eye, so it goes where the reticle is however close that is, and is drawn easing over from the tube.
- `ALauncherPickup` is the pickup. It shares `AItemPickup` with the grenade's. `scripts/editor/place_pickups.py` places both.
- `ss.GiveLauncher` gives everyone a full one, where the match runs.

## Look and sound

An original design: two pale composite tubes, canted, in an angular olive cradle with an open side, orange bands and a sight on the left. The rocket has the same colours and four swept fins.

- `scripts/blender/create_launcher.py` models both (`etc/art/launcher`), and `scripts/editor/create_launcher.py` imports them. The grip and fore-end are where the rifle's are, so **the arms hold it with the rifle's animations**. The body holds it a little further right, clear of the head.
- **The gun on the back is only for show:** shots don't hit it, nor the grenades on the belt. It hangs low, so it's no higher than the head even when crouched and doesn't give away someone behind cover (`RifleOnBack` and `LauncherOnBack` in `ASweepSnipeCharacter`). The owner sees it only in their shadow and reflections. When its owner dies, a rifle falls off the back, and grenades stay on the ragdoll's belt.
- `Player/LauncherAnimation` keys the kick, the turning tubes, the reload and the change of guns in code. Others see them on the body too.
- **A thick white trail** hangs behind a rocket for 1.6 s, so it can be seen coming and traced back. The explosion is orange, and its smoke clears in 1 s: unlike a grenade's, it isn't meant to hide anyone.
- The HUD shows the gun held and its rounds, with the other below. The launcher has its own reticle, broken and wide.

The sounds of picking it up and changing guns are made in monody, as the grenade's are: see [sticky-grenades.md](sticky-grenades.md). The rest, its shot, reload, flight and explosion, are synthesized by `scripts/editor/create_placeholder_audio.py`.

## Bots

Bots go out of their way for a launcher, further than for a grenade. They use it on anyone 7.5 to 45 m away and the rifle otherwise, lead their target and aim at its feet if they can see them, and sidestep rockets they see coming.
