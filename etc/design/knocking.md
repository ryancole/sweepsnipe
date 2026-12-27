# Knocking Things About

Weapons on the ground are physical: shots, explosions and melee knock them about. Every number is config (`USweepSnipeSettings`, category *Knocking*).

## Rules

- **What moves:** launchers and grenades to pick up, a launcher someone dropped, thrown grenades that aren't stuck to anyone, and the rifles the dead leave behind.
- **By how heavy it is.** A push is an impulse, divided by the mass: 14 kg for a launcher, 1.5 kg for a grenade. No single knock gives more than 10 m/s.

| Pushed by | Impulse (kg cm/s) | A launcher | A grenade |
|---|---|---|---|
| A bullet | 3500 | 2.5 m/s | 10 m/s |
| Melee | 4500 | 3.2 m/s | 10 m/s |
| Grenade, in the middle | 12000 | 8.6 m/s | 10 m/s |
| Rocket, in the middle | 16000 | 10 m/s | 10 m/s |

- **Explosions fade** evenly to nothing at the edge of their damage, and cover protects as it does people.
- **Bullets carry on** through what they push. It takes the bullet itself: the sweep doesn't count.
- **Melee reaches the ground**, 2.4 m from the eye, but only when the blow hits nobody.
- **A dropped launcher falls** from its owner, with the speed they had.
- **A pickup goes back to its place** 30 s after it was last knocked, if nobody took it, and for each new match. Taken elsewhere, it still comes back where it belongs. So nobody can keep the launcher from the other side for good.
- **A thrown grenade's fuse burns on.** Knocked while lying there, it flies again, and sticks to whoever it hits.
- **Players walk through pickups**, and don't kick them.

All of these are initial values, to tune by play.

## How it works

- `Combat/Knock` finds what a bullet, blast or blow reaches and works out the push, on the server.
- `AItemPickup` is a physics body, simulated by the server and followed by clients with the engine's physics replication. When it comes to rest, clients take the server's exact position: their own copy can fall asleep a few centimetres off. It's asleep until something hits it, so it stays exactly where the map has it.
- It's a `PhysicsBody` that only meets the world, so it never stops bullets, grenades, rockets or players, and clients can't disagree with the server about where anyone is.
- Its shape is the simple collision of its mesh, which `create_grenade.py` and `create_launcher.py` add.
- `AStickyGrenade` keeps its own flight (`Combat/GrenadeMath`): a push changes its velocity.
- The rifles of the dead are cosmetic, simulated by each client (`ACorpse`). For melee the server tells clients about blows that hit nobody.
