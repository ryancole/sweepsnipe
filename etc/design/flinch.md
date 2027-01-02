# Flinching

A living player is jolted by a hit: the chest is knocked the way the hit went and turned by one off to a side, and the gun jumps in the hands. It's over in 0.4 s. From the front the muzzle goes up, from behind it dips, and from a side it swings away.

## Rules

- **Only for show.** It changes nothing about aim, movement or damage. The player who was hit sees none of it in their own view or hands, only in their shadow.
- **The head doesn't move, nor do the feet.** The head is what others aim at.
- **Shots don't see it.** The damage sections stay where they'd be without it, on every client and on the server, which doesn't flinch at all. So an arm or a shoulder is drawn up to about 6 cm from where it can be hit, for a quarter of a second. That's why it's small.
- **Every hit that does damage shows it,** to the shield too, and explosions and melee. A lost packet loses the flinch, as it does the blood.

## How it works

- `Player/FlinchAnimation`: the jolt, keyframed in code as the rifle's kick is. Hits that come together add up, to a limit.
- `UVitalsComponent::OnHurt` comes with the blood, on every client, and `UBodyMeshComponent::AddHit` takes it. The mesh then works out its pose twice while it flinches: with it, which is drawn, and without, which `GetHitTransform` gives the damage sections. **Anything that decides a hit must ask `GetHitTransform`,** not the sockets.
- **Not Unreal's Physics Control,** which [the dead](corpses.md) have. It would hand the body to the physics simulation. The body's pose is finished in code and the damage sections read it, so the two would have to be kept apart, and a simulated flinch can't be tested frame by frame.
- **Range dummies don't flinch:** their body isn't a `UBodyMeshComponent`.
- The numbers are initial values, to tune by play.
