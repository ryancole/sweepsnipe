"""Import the rifle into /Game/SweepSnipe/Weapons: its meshes, textures and materials.

Run inside the editor (Python), after scripts/blender/create_rifle.py has written the files in etc/art/rifle.
Re-running rebuilds everything. No logic: UScopeDisplayComponent and ULensReflectionComponent (C++) drive the screen
and the glass.

- SM_Rifle: forward is +X, up is +Z, the origin is the grip and the scale is real. Slots: Body, Optic, Metal, Polymer,
  Marking, Screen and Lens.
- SM_Rifle_Frame, SM_Rifle_Bolt, SM_Rifle_Magazine: the same rifle in pieces, sharing its origin, for a reload to
  move. SM_Rifle_ViewFrame is the frame in first person, with a longer stock that runs out of the view.
- M_Rifle: the painted, metal and polymer surfaces, with an instance per slot (MI_Rifle*). T_Rifle_Mask gives it
  occlusion (R), worn edges (G) and grain (B); T_Rifle_Normal the fine surface texture.
- M_RifleLens: the scope's glass. For the player holding the rifle it shows the texture parameter Reflection (a capture
  looking backward), mirrored and bent by the lens's curve. Without one it's a dark coated mirror the renderer reflects in.
- M_RifleScreen: the screen. Unlit green phosphor look: shows the texture parameter Feed (the thermal capture) with a
  pixel grid, scanlines and a vignette. With no feed (others' rifles) it shows a faint idle glow.
- M_ThermalFeed: post-process material for the capture. Characters (custom stencil 1) are hot where nothing hides
  them, as heat doesn't pass through walls; the world is cold, shaded a little by surface angle and fading with
  distance, so the room reads without washing the targets out.
"""

import os

import unreal

FOLDER = "/Game/SweepSnipe/Weapons"
SOURCE = os.path.normpath(os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "..", "..", "etc", "art", "rifle"))

assets = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary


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


def import_file(file_name, asset_name, pipeline=None):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", os.path.join(SOURCE, file_name))
    task.set_editor_property("destination_path", FOLDER)
    task.set_editor_property("destination_name", asset_name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    if pipeline:
        override = unreal.InterchangePipelineStackOverride()
        override.add_pipeline(pipeline)
        task.set_editor_property("options", override)
    assets.import_asset_tasks([task])
    asset = unreal.load_asset(f"{FOLDER}/{asset_name}")
    if not asset:
        raise RuntimeError(f"Importing {file_name} made no {asset_name}")
    return asset


def import_texture(name, compression, flip_green=False):
    texture = import_file(f"{name}.png", name)
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("compression_settings", compression)
    texture.set_editor_property("flip_green_channel", flip_green)
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WEAPON)
    eal.save_asset(f"{FOLDER}/{name}")
    return texture


def parameter(material, kind, name, default, x, y):
    node = lib.create_material_expression(material, kind, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", default)
    return node


def scalar(material, name, default, x, y):
    return parameter(material, unreal.MaterialExpressionScalarParameter, name, default, x, y)


def color(material, name, default, x, y):
    return parameter(material, unreal.MaterialExpressionVectorParameter, name, unreal.LinearColor(*default, 1.0), x, y)


def rifle_material(mask, normal):
    material, path = fresh_material("M_Rifle")
    # Parameters, so the launcher (create_launcher.py) can have instances with textures of its own.
    masks = lib.create_material_expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -1000, 0)
    masks.set_editor_property("parameter_name", "Mask")
    masks.set_editor_property("texture", mask)
    masks.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    grain_normal = lib.create_material_expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -1000, 700)
    grain_normal.set_editor_property("parameter_name", "Grain")
    grain_normal.set_editor_property("texture", normal)
    grain_normal.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    inputs = {
        "Color": color(material, "Color", (0.05, 0.05, 0.05), -1000, 250),
        "EdgeColor": color(material, "EdgeColor", (0.3, 0.3, 0.3), -1000, 450),
        "Metallic": scalar(material, "Metallic", 0.0, -700, 250),
        "EdgeMetallic": scalar(material, "EdgeMetallic", 1.0, -700, 350),
        "Roughness": scalar(material, "Roughness", 0.5, -700, 450),
        "EdgeRoughness": scalar(material, "EdgeRoughness", 0.35, -700, 550),
        "Wear": scalar(material, "Wear", 1.0, -700, 650),
        "Specular": scalar(material, "Specular", 0.5, -700, 750),
    }

    def node(y, code, names, output_type):
        result = custom_node(material, -350, y, code, ["Mask"] + names, output_type)
        lib.connect_material_expressions(masks, "RGB", result, "Mask")
        for name in names:
            lib.connect_material_expressions(inputs[name], "", result, name)
        return result

    # Edges wear unevenly: the grain eats into the edge mask.
    wear = "float worn = saturate(Mask.g * smoothstep(0.35, 0.62, Mask.b) * Wear);"
    one, three = unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3
    base = node(0, f"{wear}\nreturn lerp(Color.rgb * lerp(0.75, 1.25, Mask.b), EdgeColor.rgb, worn) * lerp(0.45, 1.0, Mask.r);", ["Color", "EdgeColor", "Wear"], three)
    metal = node(200, f"{wear}\nreturn lerp(Metallic, EdgeMetallic, worn);", ["Metallic", "EdgeMetallic", "Wear"], one)
    rough = node(400, f"{wear}\nreturn saturate(lerp(Roughness + (Mask.b - 0.5) * 0.35, EdgeRoughness, worn));", ["Roughness", "EdgeRoughness", "Wear"], one)
    lib.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(inputs["Specular"], "", unreal.MaterialProperty.MP_SPECULAR)
    lib.connect_material_property(masks, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    lib.connect_material_property(grain_normal, "RGB", unreal.MaterialProperty.MP_NORMAL)
    lib.recompile_material(material)
    eal.save_asset(path)
    return material


def rifle_instance(parent, slot, colors, scalars):
    name = f"MI_Rifle{slot}"
    path = f"{FOLDER}/{name}"
    instance = unreal.load_asset(path) if eal.does_asset_exist(path) else assets.create_asset(
        name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    lib.set_material_instance_parent(instance, parent)
    for key, value in colors.items():
        lib.set_material_instance_vector_parameter_value(instance, key, unreal.LinearColor(*value, 1.0))
    for key, value in scalars.items():
        lib.set_material_instance_scalar_parameter_value(instance, key, value)
    lib.update_material_instance(instance)
    eal.save_asset(path)
    return instance


def lens_material():
    material, path = fresh_material("M_RifleLens")
    has = scalar(material, "HasReflection", 0.0, -1300, -200)
    tan = scalar(material, "ReflectionTan", 2.0, -1300, 200)
    strength = scalar(material, "ReflectionStrength", 0.4, -700, 500)
    coating = color(material, "Coating", (0.12, 0.10, 0.26), -700, -300)

    # The capture looks straight back from the eye, so its right is the view's left.
    reflection = lib.create_material_expression(material, unreal.MaterialExpressionReflectionVectorWS, -1500, 0)
    to_view = lib.create_material_expression(material, unreal.MaterialExpressionTransform, -1300, 0)
    to_view.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD)
    to_view.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_VIEW)
    lib.connect_material_expressions(reflection, "", to_view, "")
    code = "\n".join([
        "float3 d = float3(-R.x, R.y, max(-R.z, 0.02));",
        "return saturate(0.5 + 0.5 * float2(d.x, -d.y) / (d.z * Tan));",
    ])
    uv = custom_node(material, -1100, 0, code, ["R", "Tan"], unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    lib.connect_material_expressions(to_view, "", uv, "R")
    lib.connect_material_expressions(tan, "", uv, "Tan")
    # The far side of the glass throws back a second, fainter picture, upside down.
    ghost_uv = custom_node(material, -1100, 300, "return saturate(0.5 - (UV - 0.5) * 1.6);", ["UV"], unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    lib.connect_material_expressions(uv, "", ghost_uv, "UV")
    pictures = []
    for y, coordinates in ((0, uv), (300, ghost_uv)):
        sample = lib.create_material_expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -850, y)
        sample.set_editor_property("parameter_name", "Reflection")
        sample.set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/Black.Black"))
        sample.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)  # Matches the default.
        lib.connect_material_expressions(coordinates, "", sample, "UVs")
        pictures.append(sample)

    camera = lib.create_material_expression(material, unreal.MaterialExpressionCameraVectorWS, -850, 650)
    normal = lib.create_material_expression(material, unreal.MaterialExpressionPixelNormalWS, -850, 750)
    disc = lib.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -850, 850)
    code = "\n".join([
        "float glancing = pow(1.0 - saturate(dot(normalize(N), Cam)), 3.0);",
        "float amount = lerp(Strength, 1.0, glancing);",
        "float3 tint = lerp(float3(0.62, 0.80, 1.0), float3(0.95, 0.72, 1.0), saturate(glancing * 3.0));",  # Coating.
        "float r = length(UV - 0.5) * 2.0;",
        "float rim = lerp(0.35, 1.0, smoothstep(1.0, 0.86, r));",  # The barrel's shadow round the edge.
        "return Has * (Front * tint * amount + Ghost * float3(0.35, 0.25, 0.75) * 0.12) * rim;",
    ])
    glass = custom_node(material, -400, 200, code, ["Front", "Ghost", "N", "Cam", "Strength", "UV", "Has"])
    for source, output, name in ((pictures[0], "RGB", "Front"), (pictures[1], "RGB", "Ghost"), (normal, "", "N"), (camera, "", "Cam"),
                                 (strength, "", "Strength"), (disc, "", "UV"), (has, "", "Has")):
        lib.connect_material_expressions(source, output, glass, name)
    lib.connect_material_property(glass, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    # With the picture, black glass that only adds the sun's glint; without, a tinted mirror.
    base = custom_node(material, -400, -300, "return Coating.rgb * (1.0 - Has);", ["Coating", "Has"])
    lib.connect_material_expressions(coating, "", base, "Coating")
    lib.connect_material_expressions(has, "", base, "Has")
    metal = custom_node(material, -400, -100, "return 1.0 - Has;", ["Has"], unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    lib.connect_material_expressions(has, "", metal, "Has")
    rough = lib.create_material_expression(material, unreal.MaterialExpressionConstant, -400, 0)
    rough.set_editor_property("r", 0.04)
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
    uv = lib.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -1200, 300)  # Picture space.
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
    body_depth = scene_texture(unreal.SceneTextureId.PPI_CUSTOM_DEPTH, 600)
    camera = lib.create_material_expression(material, unreal.MaterialExpressionCameraVectorWS, -800, 800)
    code = "\n".join([
        "float3 n = normalize(N.xyz);",
        "float facing = saturate(dot(n, Cam));",
        "float fade = saturate(Depth.r / 8000.0);",
        "float world = lerp(0.30 + 0.12 * saturate(n.z), 0.12, fade) * (0.6 + 0.4 * facing);",
        "if (Depth.r > 1000000.0) world = 0.05;",
        # Custom depth and stencil ignore what's in front, so a body only shows where it's also the nearest surface.
        "bool visible = BodyDepth.r <= Depth.r * 1.001 + 5.0;",
        "float hot = Stencil.r > 0.5 && visible ? 0.8 + 0.2 * facing : 0.0;",
        "return max(world, hot).xxx;",
    ])
    node = custom_node(material, -400, 200, code, ["N", "Depth", "Stencil", "BodyDepth", "Cam"])
    lib.connect_material_expressions(normal, "Color", node, "N")
    lib.connect_material_expressions(depth, "Color", node, "Depth")
    lib.connect_material_expressions(stencil, "Color", node, "Stencil")
    lib.connect_material_expressions(body_depth, "Color", node, "BodyDepth")
    lib.connect_material_expressions(camera, "", node, "Cam")
    lib.connect_material_property(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.recompile_material(material)
    eal.save_asset(path)
    return material


mask = import_texture("T_Rifle_Mask", unreal.TextureCompressionSettings.TC_MASKS)
normal = import_texture("T_Rifle_Normal", unreal.TextureCompressionSettings.TC_NORMALMAP, flip_green=True)  # Blender's green is up.
surface = rifle_material(mask, normal)
materials = {
    "Body": rifle_instance(surface, "Body", {"Color": (0.270, 0.162, 0.098), "EdgeColor": (0.42, 0.31, 0.22)},
                           {"Metallic": 0.15, "EdgeMetallic": 0.6, "Roughness": 0.46, "EdgeRoughness": 0.34, "Wear": 0.6}),
    "Optic": rifle_instance(surface, "Optic", {"Color": (0.135, 0.090, 0.060), "EdgeColor": (0.27, 0.20, 0.15)},
                            {"Metallic": 0.2, "EdgeMetallic": 0.7, "Roughness": 0.48, "EdgeRoughness": 0.34, "Wear": 0.5}),
    "Metal": rifle_instance(surface, "Metal", {"Color": (0.060, 0.060, 0.064), "EdgeColor": (0.32, 0.32, 0.33)},
                            {"Metallic": 1.0, "EdgeMetallic": 1.0, "Roughness": 0.40, "EdgeRoughness": 0.28, "Wear": 0.8}),
    "Polymer": rifle_instance(surface, "Polymer", {"Color": (0.010, 0.010, 0.011), "EdgeColor": (0.022, 0.022, 0.024)},
                              {"Metallic": 0.0, "EdgeMetallic": 0.0, "Roughness": 0.78, "EdgeRoughness": 0.6, "Wear": 0.6, "Specular": 0.3}),
    "Marking": rifle_instance(surface, "Marking", {"Color": (0.62, 0.42, 0.16), "EdgeColor": (0.62, 0.42, 0.16)},
                              {"Metallic": 0.3, "EdgeMetallic": 0.3, "Roughness": 0.4, "EdgeRoughness": 0.4, "Wear": 0.0}),
    "Screen": screen_material(),
    "Lens": lens_material(),
}
thermal_material()

# The mesh. Its materials come from above, not from the file.
pipeline = unreal.InterchangeGenericAssetsPipeline()
pipeline.get_editor_property("material_pipeline").set_editor_property("import_materials", False)
pipeline.get_editor_property("material_pipeline").get_editor_property("texture_pipeline").set_editor_property("import_textures", False)
mesh_pipeline = pipeline.get_editor_property("mesh_pipeline")
mesh_pipeline.set_editor_property("build_nanite", False)
mesh_pipeline.set_editor_property("generate_lightmap_u_vs", False)
mesh_pipeline.set_editor_property("collision", False)


def import_mesh(name):
    path = f"{FOLDER}/{name}"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mesh = import_file(f"{name}.glb", name, pipeline)
    slots = []
    for old in mesh.get_editor_property("static_materials"):
        # Code finds the Screen and Lens slots by name.
        slot_name = str(old.get_editor_property("material_slot_name"))
        slot = unreal.StaticMaterial()
        slot.set_editor_property("material_interface", materials[slot_name])
        slot.set_editor_property("material_slot_name", slot_name)
        slots.append(slot)
    mesh.set_editor_property("static_materials", slots)
    eal.save_asset(path)
    return mesh


mesh = import_mesh("SM_Rifle")
pieces = [import_mesh(name) for name in ("SM_Rifle_Frame", "SM_Rifle_ViewFrame", "SM_Rifle_Bolt", "SM_Rifle_Magazine")]
for whole in (mesh, pieces[0], pieces[1]):
    if len(whole.get_editor_property("static_materials")) != len(materials):
        raise RuntimeError(f"{whole.get_name()} should have the slots {list(materials)}")

# Other players' rifles are mostly far away. The pieces are only ever seen up close.
reduction = unreal.StaticMeshReductionOptions()
reduction.set_editor_property("auto_compute_lod_screen_size", False)
levels = []
for triangles, screen_size in ((1.0, 1.0), (0.22, 0.35), (0.065, 0.12), (0.016, 0.04)):
    level = unreal.StaticMeshReductionSettings()
    level.set_editor_property("percent_triangles", triangles)
    level.set_editor_property("screen_size", screen_size)
    levels.append(level)
reduction.set_editor_property("reduction_settings", levels)
unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_lods(mesh, reduction)
eal.save_asset(f"{FOLDER}/SM_Rifle")

for old in ("M_RifleBody", "M_RifleTrim"):  # From the rifle made of basic shapes.
    if eal.does_asset_exist(f"{FOLDER}/{old}"):
        eal.delete_asset(f"{FOLDER}/{old}")

RESULT = "\n".join(
    f"{m.get_name()}: slots {[str(x.get_editor_property('material_slot_name')) for x in m.get_editor_property('static_materials')]}, "
    f"{m.get_num_triangles(0)} triangles, bounds {m.get_bounding_box().min} .. {m.get_bounding_box().max}" for m in [mesh] + pieces)
unreal.log(RESULT)
RESULT
