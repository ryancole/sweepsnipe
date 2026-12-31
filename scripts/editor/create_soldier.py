"""Import the player's soldier into /Game/SweepSnipe/Characters: the mesh SKM_Soldier, its textures and its materials.

Run inside the editor (Python), after scripts/blender/create_soldier.py has written the files in etc/art/soldier.
Re-running rebuilds everything. No logic.

- SKM_Soldier uses the mannequin's skeleton and physics asset, so its animations, damage sections and ragdoll all apply.
  Slots: Plate, Accent, Suit, Metal, Optic and Glow.
- M_Soldier: every slot's surface, with an instance per slot (MI_Soldier*). T_Soldier_Mask gives it occlusion (R), worn
  edges (G), grain (B) and painted markings (A, from 0.1); T_Soldier_Normal the fine surface texture. Emissive lights the Glow slot.
"""

import os

import unreal

FOLDER = "/Game/SweepSnipe/Characters"
PAINT = (0.33, 0.065, 0.018)  # Rust, for markings on any slot and all of Accent.
MANNEQUIN = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
SOURCE = os.path.normpath(os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "..", "..", "etc", "art", "soldier"))

assets = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary


def import_file(file_name, asset_name, options=None):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", os.path.join(SOURCE, file_name))
    task.set_editor_property("destination_path", FOLDER)
    task.set_editor_property("destination_name", asset_name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    if options:
        task.set_editor_property("options", options)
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
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_CHARACTER)
    eal.save_asset(f"{FOLDER}/{name}")
    return texture


def surface_material(mask, normal):
    path = f"{FOLDER}/M_Soldier"
    if eal.does_asset_exist(path):
        material = unreal.load_asset(path)
        lib.delete_all_material_expressions(material)
    else:
        material = assets.create_asset("M_Soldier", FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    lib.set_base_material_usage(material, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)

    def texture_node(texture, sampler, y):
        node = lib.create_material_expression(material, unreal.MaterialExpressionTextureSample, -1000, y)
        node.set_editor_property("texture", texture)
        node.set_editor_property("sampler_type", sampler)
        return node

    def parameter(kind, name, default, y):
        node = lib.create_material_expression(material, kind, -1000, y)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("default_value", default)
        return node

    masks = texture_node(mask, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, 0)
    detail = texture_node(normal, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, 1200)
    inputs = {}
    for i, (name, value) in enumerate((("Color", (0.4, 0.4, 0.4)), ("EdgeColor", (0.3, 0.3, 0.3)), ("PaintColor", PAINT))):
        inputs[name] = parameter(unreal.MaterialExpressionVectorParameter, name, unreal.LinearColor(*value, 1.0), 250 + i * 130)
    for i, (name, value) in enumerate((("Metallic", 0.0), ("EdgeMetallic", 1.0), ("Roughness", 0.5), ("EdgeRoughness", 0.35), ("Wear", 1.0), ("Emissive", 0.0))):
        inputs[name] = parameter(unreal.MaterialExpressionScalarParameter, name, value, 650 + i * 80)

    def custom(y, code, names, output_type):
        node = lib.create_material_expression(material, unreal.MaterialExpressionCustom, -400, y)
        node.set_editor_property("code", code)
        node.set_editor_property("output_type", output_type)
        pins = []
        for name in ["Mask"] + names:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", name)
            pins.append(pin)
        node.set_editor_property("inputs", pins)
        lib.connect_material_expressions(masks, "RGBA", node, "Mask")
        for name in names:
            lib.connect_material_expressions(inputs[name], "", node, name)
        return node

    # Edges wear unevenly: the grain eats into the edge mask.
    wear = "float worn = saturate(Mask.g * smoothstep(0.38, 0.62, Mask.b) * Wear);\n"
    one, three = unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3
    outputs = (
        (custom(0, wear + "float3 base = lerp(Color.rgb, PaintColor.rgb, saturate((Mask.a - 0.1) / 0.9));\nreturn lerp(base * lerp(0.78, 1.18, Mask.b), EdgeColor.rgb, worn) * lerp(0.4, 1.0, Mask.r);", ["Color", "PaintColor", "EdgeColor", "Wear"], three), unreal.MaterialProperty.MP_BASE_COLOR),
        (custom(200, wear + "return lerp(Metallic, EdgeMetallic, worn);", ["Metallic", "EdgeMetallic", "Wear"], one), unreal.MaterialProperty.MP_METALLIC),
        (custom(400, wear + "return saturate(lerp(Roughness + (Mask.b - 0.5) * 0.35, EdgeRoughness, worn));", ["Roughness", "EdgeRoughness", "Wear"], one), unreal.MaterialProperty.MP_ROUGHNESS),
        (custom(600, "return Color.rgb * Emissive;", ["Color", "Emissive"], three), unreal.MaterialProperty.MP_EMISSIVE_COLOR),
    )
    for node, target in outputs:
        lib.connect_material_property(node, "", target)
    lib.connect_material_property(masks, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    lib.connect_material_property(detail, "RGB", unreal.MaterialProperty.MP_NORMAL)
    lib.recompile_material(material)
    eal.save_asset(path)
    return material


def instance(parent, slot, color, edge, **scalars):
    name = f"MI_Soldier{slot}"
    path = f"{FOLDER}/{name}"
    result = unreal.load_asset(path) if eal.does_asset_exist(path) else assets.create_asset(
        name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    lib.set_material_instance_parent(result, parent)
    lib.set_material_instance_vector_parameter_value(result, "Color", unreal.LinearColor(*color, 1.0))
    lib.set_material_instance_vector_parameter_value(result, "EdgeColor", unreal.LinearColor(*edge, 1.0))
    for key, value in scalars.items():
        lib.set_material_instance_scalar_parameter_value(result, key, value)
    lib.update_material_instance(result)
    eal.save_asset(path)
    return result


mask = import_texture("T_Soldier_Mask", unreal.TextureCompressionSettings.TC_BC7)  # Four channels.
normal = import_texture("T_Soldier_Normal", unreal.TextureCompressionSettings.TC_NORMALMAP, flip_green=True)  # Blender's green is up.
surface = surface_material(mask, normal)
materials = {
    "Plate": instance(surface, "Plate", (0.36, 0.33, 0.275), (0.10, 0.10, 0.10), Metallic=0.0, EdgeMetallic=0.8, Roughness=0.55, EdgeRoughness=0.4, Wear=0.7),
    "Accent": instance(surface, "Accent", PAINT, (0.12, 0.11, 0.10), Metallic=0.0, EdgeMetallic=0.8, Roughness=0.5, EdgeRoughness=0.4, Wear=0.8),
    "Suit": instance(surface, "Suit", (0.016, 0.018, 0.022), (0.03, 0.03, 0.034), Metallic=0.0, EdgeMetallic=0.0, Roughness=0.8, EdgeRoughness=0.65, Wear=0.5),
    "Metal": instance(surface, "Metal", (0.07, 0.072, 0.08), (0.34, 0.34, 0.35), Metallic=1.0, EdgeMetallic=1.0, Roughness=0.42, EdgeRoughness=0.3, Wear=0.8),
    "Optic": instance(surface, "Optic", (0.03, 0.012, 0.05), (0.03, 0.012, 0.05), Metallic=1.0, EdgeMetallic=1.0, Roughness=0.08, EdgeRoughness=0.08, Wear=0.0),
    "Glow": instance(surface, "Glow", (1.0, 0.30, 0.04), (1.0, 0.30, 0.04), Metallic=0.0, EdgeMetallic=0.0, Roughness=0.4, EdgeRoughness=0.4, Wear=0.0, Emissive=6.0),
}

mannequin = unreal.load_asset(MANNEQUIN)
options = unreal.FbxImportUI()
options.set_editor_property("automated_import_should_detect_type", False)
options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
options.set_editor_property("import_as_skeletal", True)
options.set_editor_property("import_mesh", True)
options.set_editor_property("import_animations", False)
options.set_editor_property("import_materials", False)
options.set_editor_property("import_textures", False)
options.set_editor_property("create_physics_asset", False)
options.set_editor_property("skeleton", mannequin.get_editor_property("skeleton"))
data = options.get_editor_property("skeletal_mesh_import_data")
data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
data.set_editor_property("update_skeleton_reference_pose", False)
mesh_path = f"{FOLDER}/SKM_Soldier"
mesh = import_file("SKM_Soldier.fbx", "SKM_Soldier", options)
if mesh.get_editor_property("skeleton") != mannequin.get_editor_property("skeleton"):
    raise RuntimeError("SKM_Soldier isn't on the mannequin's skeleton")
mesh.set_editor_property("physics_asset", mannequin.get_editor_property("physics_asset"))

slots = []
for old in mesh.get_editor_property("materials"):
    name = str(old.get_editor_property("material_slot_name"))
    slot = unreal.SkeletalMaterial()
    slot.set_editor_property("material_interface", materials[name])
    slot.set_editor_property("material_slot_name", name)
    slots.append(slot)
if len(slots) != len(materials):
    raise RuntimeError(f"Expected the slots {list(materials)}, got {len(slots)}")
mesh.set_editor_property("materials", slots)

editor = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
editor.regenerate_lod(mesh, 4)  # Players are mostly far away.
eal.save_asset(mesh_path)


def rest_pose(asset):
    """Each bone's component-space rest transform."""
    component = unreal.SkeletalMeshComponent()
    component.set_skeletal_mesh_asset(asset)
    names = [component.get_bone_name(i) for i in range(component.get_num_bones())]
    return {str(n): component.get_ref_pose_transform(component.get_bone_index(n)) for n in names}


# The mannequin's animations only fit a mesh with the same rest pose.
ours, theirs = rest_pose(mesh), rest_pose(mannequin)
missing = sorted(set(theirs) - set(ours))
worst = max(((ours[n].translation - theirs[n].translation).length() + ours[n].rotation.angular_distance(theirs[n].rotation) * 10, n) for n in ours if n in theirs)
if missing or worst[0] > 0.1:
    raise RuntimeError(f"SKM_Soldier's rest pose differs from the mannequin's: missing bones {missing}, worst {worst}")

bounds = mesh.get_bounds()
RESULT = f"SOLDIER {mesh_path}: {len(ours)} bones, worst rest pose error {worst}, {editor.get_lod_count(mesh)} LODs, bounds {bounds.origin} +- {bounds.box_extent}, slots {[str(s.get_editor_property('material_slot_name')) for s in mesh.get_editor_property('materials')]}"
unreal.log(RESULT)
RESULT
