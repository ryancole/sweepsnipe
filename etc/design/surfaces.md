# Surfaces

What the maps are made of: stone, metal, wood or earth (`ESurface`). It decides what's seen and heard of a bullet that hits, and [what footsteps sound like](metasounds.md#by-surface). It changes nothing about the hit itself.

| Surface | What it covers | Seen | Heard |
|---|---|---|---|
| Stone | Concrete, brick, plaster, rock, glass, and whatever doesn't say | A few sparks, a glint and dust: `NS_BulletImpact` | The recordings: `MS_WorldImpact` |
| Metal | Steel, painted or not, brass, copper | A brighter glint and many sparks, hardly any dust: `NS_ImpactMetal` | The plate rings: `MS_ImpactMetal` |
| Wood | Timber, trees, and rubber and cloth, which don't spark or ring either | Splinters and pale dust, no sparks: `NS_ImpactWood` | A hollow knock: `MS_ImpactWood` |
| Earth | Soil and grass | Soil thrown up, and brown dust: `NS_ImpactEarth` | A dull thump: `MS_ImpactEarth` |

`USweepSnipeSettings::BulletImpacts` has what each looks and sounds like, and `Footsteps` has the steps. A bullet that bounces has the surface's effect, but always the ricochet's sound. 

The mark it leaves differs too, drawn by `scripts/editor/create_bullet_mark_materials.py`:

- **Stone:** a hole in a chipped crater, scorched around.
- **Metal:** a small, clean hole with a raised lip, in a dent where the paint has flaked off down to steel. On bare metal there's no paint to lose, so only the hole and the brighter dent show.
- **Wood:** a small hole in pale, freshly torn wood that ends in splinters.
- **Earth:** no hole, but a wider, shallow bowl of dark soil, with crumbs thrown around it.

## How it works

- **Each material says what it is,** with one of the engine's physical materials (`/Game/SweepSnipe/Surfaces/PM_*`). They slide and bounce as the engine's default does, so nothing moves differently.
- **Bullets hit plain meshes that have no materials** (`SM_*_Collision`), not what's drawn. So each of their triangles has the number of a material slot of the drawn mesh, where the engine looks its surface up. It's that of whatever is drawn nearest to most of the triangle. Trim such as painted lines, gaskets and lamps doesn't count: what's under it does.
- **Both are done by a script:** `.\scripts\set-surfaces.ps1`, which runs `scripts/editor/set_surfaces.py`. **Run it after building a map or a prop,** as that brings new meshes and materials. The test `SweepSnipe.World.Surfaces` fails for a mesh that was forgotten. A new material's name has to be added to the script's list, or it stops and says so.
- **Each machine looks the surface up by itself** (`SweepSnipe::FindSurface`), by a short trace at the place that was hit, or under the foot. So nothing more goes over the network, and replays from before this have it too.

## Worth knowing

- **One triangle is one surface.** A large wall with a steel door drawn on it, but no collision of the door's own, is all wall.
- **Ground is one surface per mesh:** bare rock that's only painted into Farfield's turf counts as earth.
- **Traces only know a physical material from the next step of the physics** after it first appears. In the editor outside play, and in a test that hasn't ticked, they find nothing.
- Grenades, shell casings and bodies don't use surfaces yet.
