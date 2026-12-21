"""Build the rifle's content in /Game/SweepSnipe/Weapons: the mesh SM_Rifle and its materials.

Run inside the editor (Python). Re-running rebuilds everything. No logic: UScopeDisplayComponent (C++) drives the screen.

- SM_Rifle: an original heavy anti-materiel rifle built from basic shapes and merged into one mesh. Forward is +X, up
  is +Z, the origin is the grip and the scale is real (about 1.9 m long). Long barrel with a slotted muzzle brake,
  folded bipod, box magazine ahead of the grip, big scope, and a boxy display housing beside the eyepiece whose rear
  face is the thermal screen. Slots: Body, Trim and Screen.
- M_RifleBody / M_RifleTrim: plain lit paint (dark body, lighter metal).
- M_RifleScreen: the screen. Unlit green phosphor look: shows the texture parameter Feed (the thermal capture) with a
  pixel grid, scanlines and a vignette. With no feed (others' rifles) it shows a faint idle glow.
- M_ThermalFeed: post-process material for the capture. Characters (custom stencil 1) are hot; the world is cold,
  shaded a little by surface angle and fading with distance, so the room reads without washing the targets out.
"""

import math

import unreal

FOLDER = "/Game/SweepSnipe/Weapons"
CUBE = "/Engine/BasicShapes/Cube.Cube"
CYLINDER = "/Engine/BasicShapes/Cylinder.Cylinder"
PLANE = "/Engine/BasicShapes/Plane.Plane"
BUILD_ORIGIN = unreal.Vector(0, 0, 100000)  # Out of the way while building; the merged mesh's pivot.

assets = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def fresh_material(name):
    """An empty material: the existing asset cleared (so the mesh keeps its reference), or a new one."""
    path = f"{FOLDER}/{name}"
    if eal.does_asset_exist(path):
        material = unreal.load_asset(path)
        lib.delete_all_material_expressions(material)
        return material, path
    return assets.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew()), path


def custom_node(material, x, y, code, inputs, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3):
    node = lib.create_material_expression(material, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", output_type)
    custom_inputs = []
    for name in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        custom_inputs.append(ci)
    node.set_editor_property("inputs", custom_inputs)
    return node


def paint(name, color, metallic, roughness):
    material, path = fresh_material(name)
    base = lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -400, 0)
    base.set_editor_property("parameter_name", "Color")
    base.set_editor_property("default_value", unreal.LinearColor(*color, 1.0))
    metal = lib.create_material_expression(material, unreal.MaterialExpressionConstant, -400, 200)
    metal.set_editor_property("r", metallic)
    rough = lib.create_material_expression(material, unreal.MaterialExpressionConstant, -400, 300)
    rough.set_editor_property("r", roughness)
    lib.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.recompile_material(material)
    eal.save_asset(path)
    return material


def screen_material():
    material, path = fresh_material("M_RifleScreen")
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    feed = lib.create_material_expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -800, 0)
    feed.set_editor_property("parameter_name", "Feed")
    feed.set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/Black.Black"))
    feed.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)  # Matches the default.
    texcoord = lib.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -1200, 300)
    # The screen is a plane turned on its side: its U runs up and its V to the right. Turn that into picture space
    # (u right, v down).
    uv = custom_node(material, -1000, 300, "return float2(UV.y, 1.0 - UV.x);", ["UV"], unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    lib.connect_material_expressions(texcoord, "", uv, "UV")
    lib.connect_material_expressions(uv, "", feed, "UVs")
    tint = lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -800, 400)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(0.25, 1.0, 0.3, 1.0))
    brightness = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -800, 600)
    brightness.set_editor_property("parameter_name", "Brightness")
    brightness.set_editor_property("default_value", 3.0)
    pixels = lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -800, 700)
    pixels.set_editor_property("parameter_name", "Pixels")
    pixels.set_editor_property("default_value", unreal.LinearColor(160, 100, 0, 0))
    code = "\n".join([
        "float2 cell = frac(UV * Pixels.xy);",
        "float grid = lerp(0.55, 1.0, smoothstep(0.0, 0.18, cell.x) * smoothstep(0.0, 0.18, cell.y));",
        "float scan = 0.85 + 0.15 * sin(UV.y * Pixels.y * 6.2831853);",
        "float2 d = UV - 0.5;",
        "float vignette = saturate(1.0 - dot(d, d) * 1.6);",
        "float heat = Feed.r;",
        "float level = (0.03 + heat * heat) * grid * scan * vignette;",
        "return Tint.rgb * level * Brightness;",
    ])
    node = custom_node(material, -400, 200, code, ["Feed", "UV", "Tint", "Brightness", "Pixels"])
    lib.connect_material_expressions(feed, "RGB", node, "Feed")
    lib.connect_material_expressions(uv, "", node, "UV")
    lib.connect_material_expressions(tint, "", node, "Tint")
    lib.connect_material_expressions(brightness, "", node, "Brightness")
    lib.connect_material_expressions(pixels, "", node, "Pixels")
    lib.connect_material_property(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.recompile_material(material)
    eal.save_asset(path)
    return material


def thermal_material():
    material, path = fresh_material("M_ThermalFeed")
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    material.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)

    def scene_texture(texture_id, y):
        node = lib.create_material_expression(material, unreal.MaterialExpressionSceneTexture, -800, y)
        node.set_editor_property("scene_texture_id", texture_id)
        return node

    normal = scene_texture(unreal.SceneTextureId.PPI_WORLD_NORMAL, 0)
    depth = scene_texture(unreal.SceneTextureId.PPI_SCENE_DEPTH, 200)
    stencil = scene_texture(unreal.SceneTextureId.PPI_CUSTOM_STENCIL, 400)
    camera = lib.create_material_expression(material, unreal.MaterialExpressionCameraVectorWS, -800, 600)
    code = "\n".join([
        "float3 n = normalize(N.xyz);",
        "float facing = saturate(dot(n, Cam));",
        "float fade = saturate(Depth.r / 8000.0);",
        "float world = lerp(0.30 + 0.12 * saturate(n.z), 0.12, fade) * (0.6 + 0.4 * facing);",
        "if (Depth.r > 1000000.0) world = 0.05;",
        "float hot = Stencil.r > 0.5 ? 0.8 + 0.2 * facing : 0.0;",
        "return max(world, hot).xxx;",
    ])
    node = custom_node(material, -400, 200, code, ["N", "Depth", "Stencil", "Cam"])
    lib.connect_material_expressions(normal, "Color", node, "N")
    lib.connect_material_expressions(depth, "Color", node, "Depth")
    lib.connect_material_expressions(stencil, "Color", node, "Stencil")
    lib.connect_material_expressions(camera, "", node, "Cam")
    lib.connect_material_property(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.recompile_material(material)
    eal.save_asset(path)
    return material


body = paint("M_RifleBody", (0.045, 0.05, 0.055), 0.3, 0.55)
trim = paint("M_RifleTrim", (0.2, 0.21, 0.22), 0.9, 0.35)
screen = screen_material()
thermal_material()

cube = unreal.load_asset(CUBE)
cylinder = unreal.load_asset(CYLINDER)
plane = unreal.load_asset(PLANE)
parts = []


def part(mesh, material, center, scale, rotation=(0, 0, 0)):
    """Places a basic shape (100 cm) relative to the rifle's origin. rotation is (pitch, yaw, roll) in degrees."""
    pitch, yaw, roll = rotation
    location = unreal.Vector(BUILD_ORIGIN.x + center[0], BUILD_ORIGIN.y + center[1], BUILD_ORIGIN.z + center[2])
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, location, unreal.Rotator(roll, pitch, yaw))
    comp = actor.static_mesh_component
    comp.set_static_mesh(mesh)
    comp.set_material(0, material)
    actor.set_actor_scale3d(unreal.Vector(*[s / 100.0 for s in scale]))
    parts.append(actor)


def box(material, x, y, z, rotation=(0, 0, 0)):
    """A box from its extents in cm: x, y and z are (min, max)."""
    part(cube, material, [(a + b) / 2 for a, b in (x, y, z)], [b - a for a, b in (x, y, z)], rotation)


def rod_x(material, x, radius, y=0.0, z=0.0):
    """A cylinder along X from x[0] to x[1]."""
    part(cylinder, material, ((x[0] + x[1]) / 2, y, z), (2 * radius, 2 * radius, x[1] - x[0]), (90, 0, 0))


def rod_y(material, y, radius, x=0.0, z=0.0):
    part(cylinder, material, (x, (y[0] + y[1]) / 2, z), (2 * radius, 2 * radius, y[1] - y[0]), (0, 0, 90))


def rod_z(material, z, radius, x=0.0, y=0.0):
    part(cylinder, material, (x, y, (z[0] + z[1]) / 2), (2 * radius, 2 * radius, z[1] - z[0]))


# Receiver and stock.
box(body, (-10, 42), (-3.5, 3.5), (0, 9))
box(trim, (-6, 36), (-2, 2), (9, 10.5))  # Top rail.
box(body, (-46, -10), (-3, 3), (-2, 8.5))
box(body, (-46, -24), (-3, 3), (-9, -2))
box(trim, (-52, -46), (-3.5, 3.5), (-10, 9.5))  # Butt pad.
box(body, (-40, -18), (-2.5, 2.5), (8.5, 11))  # Cheek riser.
for x in (-36, -32, -28):  # Grip grooves on the stock.
    box(trim, (x, x + 1.5), (-3.2, 3.2), (-1, 6))

# Grip, trigger guard, magazine.
part(cube, body, (-3, 0, -7), (5, 3.2, 14), (15, 0, 0))  # Raked pistol grip.
box(trim, (0, 9), (-1, 1), (-5, -4.2))
box(trim, (8, 9), (-1, 1), (-5, 0))
box(body, (8, 17), (-2.8, 2.8), (-17, 0))
box(trim, (7.5, 17.5), (-3.2, 3.2), (-18.5, -17))

# Handguard, barrel, muzzle brake.
box(body, (42, 64), (-3.2, 3.2), (0.5, 8))
for x in (46, 51, 56):  # Vents in the handguard's side.
    box(trim, (x, x + 2.5), (-3.4, 3.4), (3, 6))
rod_x(trim, (42, 127), 1.7, z=4.5)
rod_x(body, (62, 70), 2.4, z=4.5)  # Barrel collar.
box(trim, (126, 138), (-2.8, 2.8), (1.8, 7.2))
for x in (128.5, 132.5):
    box(body, (x, x + 2), (-3.4, 3.4), (2.2, 6.8))  # Brake baffles.

# Folded bipod under the handguard.
box(trim, (60, 64), (-2, 2), (-1.5, 1))
for y in ((1, 2.4), (-2.4, -1)):
    box(trim, (64, 96), y, (-0.8, 0.6))
    box(body, (95, 98), (y[0] - 0.4, y[1] + 0.4), (-1.6, 0.8))  # Feet.

# Scope.
box(body, (2, 6), (-1.5, 1.5), (10.5, 13.5))
box(body, (20, 24), (-1.5, 1.5), (10.5, 13.5))
rod_x(body, (-4, 30), 2.5, z=16)
rod_x(body, (26, 38), 3.6, z=16)
rod_x(trim, (37.5, 38.2), 3.2, z=16)  # Lens rim.
rod_x(body, (-10, -3), 3.0, z=16)
rod_z(trim, (18, 20.5), 1.4, x=12)
rod_y(trim, (2, 4.5), 1.2, x=12, z=16)

# Bolt handle on the right.
rod_y(trim, (3.5, 8), 0.8, x=18, z=6)
box(body, (17, 19.5), (7.5, 10), (4.8, 7.2))

# Display housing beside the eyepiece; its rear face is the screen.
box(body, (-16, -6), (-10.6, -3.1), (6.5, 13))
box(trim, (-16.6, -16), (-10.6, -3.1), (6.5, 7.2))  # Lower lip.
box(trim, (-16.6, -16), (-10.6, -3.1), (12.3, 13))  # Hood.
SCREEN_W, SCREEN_H = 6.4, 4.0
part(plane, screen, (-16.05, -6.85, 9.75), (SCREEN_H, SCREEN_W, 1), (90, 0, 0))  # Plane normal +Z turned to -X.

# Merge into one mesh, pivot at the build origin (the grip).
mesh_path = f"{FOLDER}/SM_Rifle"
if eal.does_asset_exist(mesh_path):
    eal.delete_asset(mesh_path)
settings = unreal.MeshMergingSettings()
settings.set_editor_property("merge_materials", False)
settings.set_editor_property("merge_equivalent_materials", True)
settings.set_editor_property("merge_physics_data", False)
settings.set_editor_property("generate_light_map_uv", False)
settings.set_editor_property("allow_distance_field", False)
pivot_custom = [v for v in dir(unreal.MeshMergePivotType) if "CUSTOM" in v.upper()][0]
settings.set_editor_property("pivot_type", getattr(unreal.MeshMergePivotType, pivot_custom))
settings.set_editor_property("custom_pivot_location", BUILD_ORIGIN)
options = unreal.MergeStaticMeshActorsOptions()
options.set_editor_property("base_package_name", f"{FOLDER}/Rifle")  # The merge adds the SM_ prefix.
options.set_editor_property("destroy_source_actors", True)
options.set_editor_property("spawn_merged_actor", False)
options.set_editor_property("mesh_merging_settings", settings)
unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).merge_static_mesh_actors(parts, options)
for actor in parts:  # In case the merge left any behind.
    if actor and unreal.SystemLibrary.is_valid(actor):
        actors.destroy_actor(actor)

# Name the slots so code can find the screen.
mesh = unreal.load_asset(mesh_path)
names = {body.get_name(): "Body", trim.get_name(): "Trim", screen.get_name(): "Screen"}
slots = []
for old in mesh.get_editor_property("static_materials"):
    material = old.get_editor_property("material_interface")
    slot = unreal.StaticMaterial()
    slot.set_editor_property("material_interface", material)
    slot.set_editor_property("material_slot_name", names.get(material.get_name() if material else "", "Body"))
    slots.append(slot)
mesh.set_editor_property("static_materials", slots)
slots = mesh.get_editor_property("static_materials")
mesh.set_editor_property("nanite_settings", unreal.MeshNaniteSettings())
eal.save_asset(mesh_path)

bounds = mesh.get_bounding_box()
RESULT = f"{mesh_path}: slots {[str(s.get_editor_property('material_slot_name')) for s in slots]}, bounds {bounds.min} .. {bounds.max}"
unreal.log(RESULT)
RESULT
