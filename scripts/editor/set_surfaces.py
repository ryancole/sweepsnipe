"""Says what everything in the maps is made of, for what a bullet does where it hits: see etc/design/surfaces.md. Run it with
scripts/set-surfaces.ps1 after building a map or a prop, as both bring meshes and materials that don't say.

- PM_Stone, PM_Metal, PM_Wood and PM_Earth, in /Game/SweepSnipe/Surfaces: the engine's physical materials. They slide and bounce as
  its default does, so nothing moves differently.
- Every material of the maps and props gets one of them, by its name. One that isn't listed here is an error.
- Bullets don't hit what's drawn, but a plain mesh for collision with no materials. Each of its triangles gets the slot of the surface
  that's drawn nearest to most of it.
"""
import collections
import os
import traceback

import unreal

eal = unreal.EditorAssetLibrary
assets = unreal.AssetToolsHelpers.get_asset_tools()
query, spatial, slots_of = unreal.GeometryScript_MeshQueries, unreal.GeometryScript_MeshSpatial, unreal.GeometryScript_Materials
FOLDER = "/Game/SweepSnipe/Surfaces"
MAPS, PROPS = "/Game/SweepSnipe/Maps", "/Game/SweepSnipe/Props"
TYPES = {"Stone": 1, "Metal": 2, "Wood": 3, "Earth": 4}  # As in DefaultEngine.ini and ESurface.

SURFACES = {
    # Glass and lamps crack and leave dust as stone does. Paint on the ground is on concrete.
    "Stone": """Concrete ConcreteDark MossyConcrete MossyConcreteDark Plaster HazardPaint Marking Glass Basalt Sandstone Rock Pebble Ashlar AshlarDark
        Mortar Asphalt Brick Slate Board BoardDark LampWarm LampCool LampPale Lamp PropRock RopewayRock SpillwayRock""",
    "Metal": """SteelTeal SteelDark SteelBare SteelRed Cladding HullRed HullWhite Orange SignalOrange Bronze Brass Copper Iron PanelWhite PanelGrey
        PaintWhite PaintPlum PaintLime CarBlue CarCream""",
    # Rubber and cloth don't spark or ring either.
    "Wood": "Wood WoodDark Timber TimberDark Bark Twig Rubber Black FlagRed FlagBlue RopewayFlag",
    "Earth": "Ground FarfieldGround RopewayGround Needles Blades Stems Heather Straw Sage FarfieldLeaf",
}
NO_SURFACE = "Drydock Prop Farfield Spillway RopewayCloud SpillwayFalls SpillwayJet SpillwayPool SpillwayWater SpillwayLamp DrydockLamp PropLamp".split()
# Thin, on top of something else. What's under it decides.
TRIM = "Marking HazardPaint Black Rubber LampWarm LampCool LampPale".split()
SURFACE_OF = {name: surface for surface, names in SURFACES.items() for name in names.split()}

# What's hidden and only collides, and the pieces that show it: every mesh whose name starts so.
SHOWN_BY = {"SM_Farfield_Solid": ("SM_Farfield_Ground", "SM_Farfield_Far", "SM_Farfield_Scarp"),
            "SM_Ropeway_MesaSolid": ("SM_Ropeway_MesaTop", "SM_Ropeway_MesaSide"),
            "SM_Ropeway_StackSolid": ("SM_Ropeway_StackTop", "SM_Ropeway_StackSide")}
SPACING, MOST = 40.0, 12  # Between the points looked at on a triangle (cm), and how many along a side.


ONLY = [word[6:].split("+") for word in unreal.SystemLibrary.get_command_line().split() if word.startswith("-Only=")]
ONLY = ONLY[0] if ONLY else None


def listed(folder, cls):
    found = unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path(folder, True)
    return {str(a.asset_name): a.get_asset() for a in found if str(a.asset_class_path.asset_name) in cls}


def make_physical():
    result = {}
    for name, number in TYPES.items():
        path = f"{FOLDER}/PM_{name}"
        made = unreal.load_asset(path) if eal.does_asset_exist(path) else assets.create_asset(f"PM_{name}", FOLDER, unreal.PhysicalMaterial, unreal.PhysicalMaterialFactoryNew())
        made.set_editor_property("surface_type", getattr(unreal.PhysicalSurface, f"SURFACE_TYPE{number}"))
        eal.save_loaded_asset(made, False)
        result[name] = made
    return result


def tag_materials(physical):
    kinds = collections.Counter()
    for name, material in {**listed(MAPS, ("Material", "MaterialInstanceConstant")), **listed(PROPS, ("Material", "MaterialInstanceConstant"))}.items():
        short = name.split("_")[-1]
        if short in NO_SURFACE:
            continue
        surface = SURFACE_OF.get(short)
        if not surface:
            raise RuntimeError(f"{name}: add {short} to SURFACES in set_surfaces.py")
        kinds[surface] += 1
        overrides = {"phys_material": physical[surface]}
        if isinstance(material, unreal.MaterialInstanceConstant):
            overrides["override_phys_material"] = True  # Or it has its parent's.
        if any(material.get_editor_property(key) != value for key, value in overrides.items()):
            for key, value in overrides.items():
                material.set_editor_property(key, value)
            eal.save_loaded_asset(material, False)
    unreal.log(f"SURFACES: materials {dict(kinds)}")


def load_mesh(asset):
    mesh, outcome = unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh_v2(asset, unreal.DynamicMesh(), unreal.GeometryScriptCopyMeshFromAssetOptions(),
                                                                                     unreal.GeometryScriptMeshReadLOD(unreal.GeometryScriptLODType.SOURCE_MODEL, 0))
    if outcome != unreal.GeometryScriptOutcomePins.SUCCESS:
        raise RuntimeError(f"Couldn't read {asset.get_name()}")
    return mesh


def points_on(a, b, c):
    """Spread evenly over a triangle, none on its edges, where something else begins."""
    longest = max((b - a).length(), (c - b).length(), (a - c).length())
    n = max(2, min(MOST, int(longest / SPACING) + 1))
    for i in range(n):
        for j in range(n - i):
            u, v = (i + 1 / 3) / n, (j + 1 / 3) / n
            yield a + (b - a) * u + (c - a) * v


def name_in(slot):
    material = slot.get_editor_property("material_interface")
    return material.get_name().split("_")[-1] if material else ""


def surface_in(slot):
    return SURFACE_OF.get(name_in(slot))


def load_drawn(shown):
    """What's drawn, in one mesh. Its triangles have their surface's number for a material, and trim is left out."""
    drawn = unreal.DynamicMesh()
    for asset in shown:
        piece = load_mesh(asset)
        for index, slot in enumerate(asset.get_editor_property("static_materials")):
            surface = None if name_in(slot) in TRIM else surface_in(slot)
            slots_of.remap_material_i_ds(piece, index, 1000 + TYPES.get(surface, 0))  # Past any slot, or the next ones would mix with it.
        slots_of.delete_triangles_by_material_id(piece, 1000)
        unreal.GeometryScript_MeshEdits.append_mesh(drawn, piece, unreal.Transform())
    return drawn


def tag_collision(mesh, solid, shown):
    """shown: the meshes that show it, all in the same place."""
    slots = list(mesh.get_editor_property("static_materials"))
    own = {}
    for index, slot in enumerate(slots):
        if surface_in(slot) and (surface_in(slot) not in own or name_in(slots[own[surface_in(slot)]]) in TRIM):
            own[surface_in(slot)] = index
    if shown != [mesh]:  # It needs a slot of each surface that its pieces have.
        for piece in shown:
            for slot in piece.get_editor_property("static_materials"):
                if surface_in(slot) and name_in(slot) not in TRIM and surface_in(slot) not in own:
                    own[surface_in(slot)] = len(slots)
                    slots.append(slot)
        mesh.set_editor_property("static_materials", slots)
    drawn, dynamic = load_drawn(shown), load_mesh(solid)
    if not query.get_num_triangle_i_ds(drawn):
        unreal.log(f"SURFACES: {mesh.get_name()} is left as it is: cloud or water, which bullets go through")
        return
    bvh = spatial.build_bvh_for_mesh(drawn)[1]
    options = unreal.GeometryScriptSpatialQueryOptions()
    kinds = {number: name for name, number in TYPES.items()}
    counts, mixed, furthest = collections.Counter(), 0, 0.0
    slots_of.enable_material_i_ds(dynamic)
    for triangle in range(query.get_num_triangle_i_ds(dynamic)):
        valid, a, b, c = query.get_triangle_positions(dynamic, triangle)[-4:]
        if not valid:
            continue
        votes = collections.Counter()
        for point in points_on(a, b, c):
            near = spatial.find_nearest_point_on_mesh(drawn, bvh, point, options)
            hit = next(x for x in (near if isinstance(near, tuple) else (near,)) if isinstance(x, unreal.GeometryScriptTrianglePoint))
            if hit.valid:
                number = slots_of.get_triangle_material_id(drawn, hit.triangle_id)
                votes[kinds[(number[0] if isinstance(number, tuple) else number) - 1000]] += 1
                furthest = max(furthest, (hit.position - point).length())
        if not votes:
            raise RuntimeError(f"{mesh.get_name()}: nothing is drawn by a triangle")
        surface = votes.most_common(1)[0][0]
        mixed += votes[surface] < 0.7 * sum(votes.values())
        counts[surface] += 1
        slots_of.set_triangle_material_id(dynamic, triangle, own[surface], True)
    write = unreal.GeometryScriptCopyMeshToAssetOptions()
    for key, value in (("enable_recompute_normals", False), ("enable_recompute_tangents", False), ("replace_materials", True), ("emit_transaction", False),
                       ("new_materials", [s.get_editor_property("material_interface") for s in slots]),
                       ("new_material_slot_names", [str(s.get_editor_property("material_slot_name")) for s in slots])):
        write.set_editor_property(key, value)
    _, outcome = unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(dynamic, solid, write, unreal.GeometryScriptMeshWriteLOD())
    if outcome != unreal.GeometryScriptOutcomePins.SUCCESS:
        raise RuntimeError(f"Couldn't write {solid.get_name()}")
    eal.save_loaded_asset(solid, False)
    if shown != [mesh]:
        eal.save_loaded_asset(mesh, False)
    unreal.log(f"SURFACES: {mesh.get_name()} {dict(counts)}, {mixed} mixed, drawn up to {furthest:.0f} cm away")


def run():
    physical = make_physical()
    tag_materials(physical)
    meshes = {**listed(MAPS, ("StaticMesh",)), **listed(PROPS, ("StaticMesh",))}
    for name, mesh in sorted(meshes.items()):
        solid = mesh.get_editor_property("complex_collision_mesh")
        if solid and (not ONLY or name in ONLY):
            shown = [m for n, m in sorted(meshes.items()) if n.startswith(SHOWN_BY[name]) and not n.endswith("_Collision")] if name in SHOWN_BY else [mesh]
            tag_collision(mesh, solid, shown)
    unreal.log("SURFACES DONE")


try:
    run()
except Exception:
    unreal.log_error("SURFACES FAILED: " + traceback.format_exc().replace("\n", " | "))
unreal.SystemLibrary.quit_editor()
