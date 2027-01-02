# Corpses

Whoever dies leaves a ragdoll, thrown the way the shot went. For a second its muscles still pull: a hit from the front folds the body up, one from behind arches it, and either way the knees give way. A headshot throws the back after the head instead.

## Rules

- **Only for show.** Each client simulates its own and the dedicated server has none. Players and bullets push corpses, but they never stop or slow anything.
- **After a headshot the muscles let go sooner,** in 0.7 of the time.
- **A fall doesn't bend it,** as nothing hit it.

## How it works

- `ACorpse` (`Effects/Corpse`) copies the pose the player was drawn in, pushes the body (`Push`) and tenses its muscles (`Tense`).
- **The muscles are Unreal's Physics Control plugin:** one control for each joint, which turns it towards a pose. That's the one the player died in, with the back, hips and knees bent (`GetFold`). `Tick` weakens them steadily, then removes them, so that the body can come to rest.
- **The pose is taken from the bones, not the animation,** as much of it is made in code (`UBodyMeshComponent`).
- **Only joints between neighbours have muscles.** The physics asset also ties the shins to the hips, and muscles there fought those in the knees.
- **Just holding the pose didn't show:** the body is in the air for the first half second. So they have to bend it.
- `CorpseTensionSeconds` and `CorpseTension` in the settings say how long and how hard. 0 seconds leaves it limp at once, as before. The arms and legs have less (constants in `Corpse.cpp`). All were tuned by pictures, not yet by play.
