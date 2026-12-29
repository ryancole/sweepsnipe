# Sticky Grenades

A thrown grenade that sticks to players and bounces off everything else. It plays like Halo 3's plasma grenade; as with sweep sniping, only the feel is borrowed. Every number is config (`USweepSnipeSettings`, category *Grenades*).

## Rules

- **Two per spawn, two at most.**
- **Pickups on the map** give one each to a player with room, by walking over them. Each comes back 30 s after it's taken, and every one is back for each new match of a duel. If two players reach one together, the closer gets it. They glow steadily; a thrown grenade pulses.
- **Everyone sees how many you carry,** on your belt, one on each hip. The one being thrown leaves the belt as the throw begins.
- **E throws.** It drops you out of the scope and keeps your hands off the rifle for 0.8 s; the grenade leaves the hand 0.25 s in. Not while reloading, in a melee, dead, or in a phase of the match where firing isn't allowed.
- **Sticks to anything with damage sections** (players and dummies), at the point it touched, and moves with that body part. Never to the world, and in flight never to the thrower.
- **Still sticky on the ground.** Whoever steps on one that has landed gets it stuck to them, usually on a shin, the thrower included. The fuse doesn't restart.
- **Can be knocked away** by a shot, another explosion or melee, as pickups can, unless it's stuck to someone: see [knocking.md](knocking.md).
- **Bounces** off world geometry, then slides to a stop.
- **Fuse: 3 s, from sticking or coming to rest.** It's lit once: if the player it's stuck to dies, the grenade falls off and the same fuse keeps burning. One that never settles lights after 8 s of flight.
- **Explosion:** kills through any shield within **3.96 m** (1.3 wu). Beyond that, 115 damage (a full shield plus full health) falling linearly to nothing at **12.9 m** (4.23 wu). Whoever it's stuck to always dies.
- **Cover protects.** A body part counts only if nothing in the world blocks the line to the explosion.
- **It hurts the thrower too.** Killing only yourself scores nobody a point; taking your opponent with you scores.
- **Slight magnetism:** in flight, passing within 0.5 wu (1.5 m) of a player it bends toward them by up to 90°/s, if they're within 45° of the way it's going. Speed doesn't change.
- **Matches don't share grenades:** any left in the world are removed when a duel starts over. They stay when a player respawns.

The fuse and radii come from the brief for this feature (second-hand Halo 3 figures, not checked). Throw speed, bounce, friction and magnetism are initial values, to tune by play.

## Differences from Halo 3

- **Not to corpses.** Ragdolls are cosmetic and each client simulates its own, so the server doesn't know where they are. Explosions do throw them about.
- **No vehicles**, because the game has none. Anything given a `UDamageSectionsComponent` becomes sticky.
- **No spike grenade** (directional shrapnel).

## How it works

- `Combat/GrenadeMath` is the pure part: one tick of flight, bounce, magnetism, and damage by distance. It runs on the same fixed 30 Hz simulation as the rifle.
- `AStickyGrenade` is the replicated grenade. The server decides every bounce, stick and explosion and sends its state only when one happens; clients run the same steps in between, and ease out any difference. A client that sees a grenade touch a player holds it there for a few ticks until the server confirms.
- **No rewinding.** Unlike a bullet, the grenade itself comes from the server, so the thrower sees it and its target equally late: what they see meet, meets.
- `UGrenadeComponent` holds the count and throws. **The throw hides the latency:** the thrower's screen starts it at once, and the server takes the round trip out of the 0.25 s before release, so the grenade appears on time up to that much ping. The server launches it from its own view of the thrower, so clients send no positions.

- **It knocks rockets off course,** as [another rocket](rocket-launcher.md) does, and [things on the ground](knocking.md) about.

`AGrenadePickup` is the pickup. `scripts/editor/place_pickups.py` places them on the maps: fair to both ends in the duel maps, some near cover on each side and some contested in the middle. Its positions are initial values, to tune by play.

## Look and sound

An original design, blue like its inspiration but its own shape: three lacquered plates spiral around a glowing core, held by lit clasps, with a spoked port at the top. The core's glow pulses faster as the fuse burns.

- `scripts/blender/create_grenade.py` models it (`etc/art/grenade`), and `scripts/editor/create_grenade.py` imports it with its materials.
- **In flight and while armed it trails blue wisps.** Pickups have a steady glow and no wisps, so an armed grenade is never mistaken for one.
- **It explodes into a cloud of blue smoke** that fills the kill radius and clears in 1.8 s (`GrenadeSmokeSeconds`). The smoke hides what's behind it, which matters to a sniper.
- `Effects/PlasmaSmoke` draws both: soft sprites whose whole life is worked out from how they start, in C++ like the bullet trail rather than a Niagara asset, so it can be read and tested.

The sounds are made in monody (`etc/audio/SoundEffects.monody.json`) out of synths and recordings from MOSS-SoundEffect, with an electric hum running through them, as the grenade is a charge of energy. `scripts/audio/cut_effects.py` cuts monody's render and `scripts/editor/import_effects.py` imports it. The fuse is a hum that rises and throbs faster, and lasts `GrenadeFuseSeconds`: make it again if that changes. The explosion is 3 dB quieter than the rocket's. In first person the left hand leaves the rifle, comes up with a grenade, throws it and goes back (`Player/ThrowAnimation`, keyed in code like the reload). It lets go at `GrenadeReleaseSeconds`, about where the real grenade appears on screen. Others see the same throw on the body, with keys of its own, along the thrower's aim. The chest turns into it, but the head stays put, so throwing doesn't move the headshot target. The server tells them when it starts and how soon the grenade leaves, so the arm swings faster the higher the thrower's ping, but never in under 0.1 s. It runs on the server too, so the damage sections follow the arm.
