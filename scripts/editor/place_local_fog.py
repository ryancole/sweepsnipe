"""Places the local fog on the maps that have any, and saves them: what stands over Ropeway's cloud, and the mist down Spillway's drains.

Run inside the editor (Python) with no unsaved changes. It replaces only the fog volumes (ALocalFogVolume) and leaves the rest of each map
alone, so rerun it after changing the numbers here or rebuilding a map with its create script. To do some of the maps only, set ONLY to
their paths before running it.

Nobody may hide in it, or behind it: a map's fog ends below the lowest place one can stand on, so it's never between two players. Anything
that reaches higher is refused here.

Each is a ball, whatever its scale: the engine takes the largest. It thins toward its edge and, from `level` up, with height. Both count:
with either density at 0 there's no fog at all. The sun and the sky light it, but nothing shades it.
"""
import unreal

M = 100.0  # cm per metre
BALL = 5.0  # Radius in metres at a scale of 1 (ULocalFogVolumeComponent::GetBaseVolumeSize).


def rotated(balls):
    """Balls and their copies rotated 180 degrees about the centre (every map's symmetry)."""
    return balls + [(-x, -y, z, radius) for x, y, z, radius in balls]


# `top`: no fog reaches higher (m). `level`: where it starts to thin (m). `balls`: middle and radius (m).
# `density`: toward the middle, and with depth. `thinning`: how quickly with height. `glow`: light of its own.
FOG = {
    # Banks lying in the cloud, whose top is about 33 m down. Lowest ground: the ledges, at -5, and the Kill Z at -8.
    "/Game/Maps/Ropeway": dict(
        top=-10.0, level=-27.0, density=(0.45, 0.5), thinning=500.0, albedo=(0.95, 0.97, 1.0), glow=(0.40, 0.44, 0.52), forward=0.2,
        balls=[(0, 0, -52, 40)] + rotated([(10, 38, -60, 48), (-24, 62, -64, 50), (66, 34, -62, 48), (72, -22, -66, 54), (38, -66, -64, 52), (104, 74, -74, 60)])),
    # Over the pools, which are 21.2 m down, inside the shafts. The water round them is at -8.2, and the walkways at -4.
    "/Game/Maps/Spillway": dict(
        top=-9.0, level=-19.0, density=(0.5, 0.35), thinning=350.0, albedo=(0.62, 0.74, 0.82), glow=(0.0, 0.0, 0.0), forward=0.2,
        balls=rotated([(-19, 13, -31, 21.5)])),
}

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

for path, fog in FOG.items():
    for x, y, z, radius in fog["balls"]:
        if z + radius > fog["top"]:
            raise RuntimeError(f"{path}: the fog at ({x}, {y}) reaches {z + radius:.1f} m, above {fog['top']:.1f}")

counts = []
for path, fog in FOG.items():
    if path not in globals().get("ONLY", FOG):
        continue
    if not level_editor.load_level(path):
        raise RuntimeError(f"Couldn't load {path}")
    for actor in actors.get_all_level_actors():
        if isinstance(actor, unreal.LocalFogVolume):
            actors.destroy_actor(actor)
    for index, (x, y, z, radius) in enumerate(fog["balls"]):
        actor = actors.spawn_actor_from_class(unreal.LocalFogVolume, unreal.Vector(x * M, y * M, z * M), unreal.Rotator(0, 0, 0))
        actor.set_actor_label(f"LocalFog{index}")
        actor.set_folder_path("Lighting/Fog")
        actor.set_actor_scale3d(unreal.Vector(radius / BALL, radius / BALL, radius / BALL))
        component = actor.get_component_by_class(unreal.LocalFogVolumeComponent)
        for key, value in (("radial_fog_extinction", fog["density"][0]), ("height_fog_extinction", fog["density"][1]), ("height_fog_falloff", fog["thinning"]),
                           ("height_fog_offset", (fog["level"] - z) / radius), ("fog_phase_g", fog["forward"]),
                           ("fog_albedo", unreal.LinearColor(*fog["albedo"], 1.0)), ("fog_emissive", unreal.LinearColor(*fog["glow"], 1.0))):
            component.set_editor_property(key, value)
    if not level_editor.save_current_level():
        raise RuntimeError(f"Couldn't save {path}")
    counts.append(f"{path} {len(fog['balls'])}")

RESULT = "Local fog placed: " + ", ".join(counts)
unreal.log(RESULT)
RESULT
