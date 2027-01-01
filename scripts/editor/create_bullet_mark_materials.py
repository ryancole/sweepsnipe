"""Makes the decals a bullet leaves where it hits, in /Game/SweepSnipe/Effects, one for each surface (etc/design/surfaces.md):

- M_BulletMark, on stone: a dark hole, a chipped crater around it, and a soft scorch that fades out before the decal's edge.
- M_BulletMarkMetal: a small round hole with a raised lip, in a dent where the paint has flaked off down to bright steel.
- M_BulletMarkWood: a small hole in pale, freshly torn wood that ends in splinters.
- M_BulletMarkEarth: no hole, but a shallow bowl of dark, dug-up soil, with crumbs of it thrown around.

All drawn from UV 0..1, no textures. Surfaces side-on to the decal are left out, or it would smear along them. No logic: C++
(Effects/BulletMark.cpp) places, sizes and turns them. Run in the editor's Python (e.g. through unreal-mcp). Rerunning rebuilds the
assets in place.
"""
import unreal

PACKAGE = "/Game/SweepSnipe/Effects"
FLOAT1, FLOAT3 = unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3

# How far out a pixel is, 0 in the middle and 1 at the edge, and a jagged line around it.
SHAPE = """
struct FNoise
{
	float Hash(float2 Q) { return frac(sin(dot(Q, float2(127.1, 311.7))) * 43758.5453); }
	float Value(float2 Q)
	{
		float2 I = floor(Q), F = frac(Q);
		F = F * F * (3.0 - 2.0 * F);
		return lerp(lerp(Hash(I), Hash(I + float2(1, 0)), F.x), lerp(Hash(I + float2(0, 1)), Hash(I + float2(1, 1)), F.x), F.y);
	}
} Noise;
float2 P = UV * 2.0 - 1.0;
float D = length(P);
float2 Out = P / max(D, 0.001);
float A = atan2(P.y, P.x);
float Jag = sin(A * 3.0 + 1.3) * 0.40 + sin(A * 7.0 + 0.4) * 0.35 + sin(A * 13.0 + 2.1) * 0.25;
"""

# Each: what all its outputs share, then color, opacity, roughness, metallic and normal. A normal that leans toward the middle is a wall of a hole.
MARKS = {
    "M_BulletMark": ("""
float Hole = 1.0 - smoothstep(0.20, 0.27, D * (1.0 + 0.08 * Jag));
float Chip = 1.0 - smoothstep(0.42, 0.50, D * (1.0 + 0.28 * Jag));
""", """
float3 Chipped = lerp(float3(0.02, 0.018, 0.016), float3(0.16, 0.15, 0.14), Chip);
return lerp(Chipped, float3(0.004, 0.004, 0.004), Hole);
""", "return saturate(max(max(Hole, Chip * 0.9), 0.45 * pow(saturate(1.0 - D), 1.5)));", "return 0.95;", "return 0.0;", """
float Slope = Chip * smoothstep(0.05, 0.30, D) * (0.8 + 0.3 * Jag);
return normalize(float3(-Out * Slope, 1.0));
"""),
    "M_BulletMarkMetal": ("""
float Hole = 1.0 - smoothstep(0.15, 0.18, D * (1.0 + 0.03 * Jag));
float Lip = smoothstep(0.15, 0.19, D) * (1.0 - smoothstep(0.22, 0.27, D));
float Flaked = 1.0 - smoothstep(0.43, 0.46, D * (1.0 + 0.30 * Jag) + 0.10 * (Noise.Value(P * 9.0) - 0.5));
float Scratch = Noise.Value(float2(A * 14.0, D * 3.0));
""", """
float3 Steel = float3(0.50, 0.49, 0.47) * lerp(0.62, 1.0, Scratch);
Steel = lerp(Steel, float3(0.72, 0.70, 0.67), Lip);
Steel *= lerp(0.35, 1.0, smoothstep(0.17, 0.36, D + 0.15 * Lip));
return lerp(Steel, float3(0.003, 0.003, 0.003), Hole);
""", "return saturate(max(Hole, Flaked * 0.97));", "return lerp(lerp(0.42, 0.28, Lip), 0.9, Hole);", "return 1.0 - Hole;", """
float Dent = smoothstep(0.24, 0.32, D) * (1.0 - smoothstep(0.36, 0.48, D)) * 0.45;
float Raised = smoothstep(0.20, 0.23, D) * (1.0 - smoothstep(0.25, 0.28, D)) * 0.8 - smoothstep(0.14, 0.16, D) * (1.0 - smoothstep(0.18, 0.21, D)) * 0.8;
return normalize(float3(Out * (Raised - Dent), 1.0));
"""),
    "M_BulletMarkWood": ("""
float Hole = 1.0 - smoothstep(0.17, 0.21, D * (1.0 + 0.18 * Jag));
float Splinter = pow(Noise.Value(float2(A * 5.1 + 20.0, 3.0)), 1.5) * 0.30 + Noise.Value(float2(A * 13.0 + 40.0, 7.0)) * 0.12;
float Torn = 1.0 - smoothstep(0.0, 0.035, D - (0.24 + Splinter));
float Fiber = Noise.Value(float2(A * 22.0, D * 2.5));
""", """
float3 Fresh = lerp(float3(0.30, 0.17, 0.075), float3(0.66, 0.46, 0.25), Fiber);
Fresh *= lerp(0.30, 1.0, smoothstep(0.18, 0.32, D));
return lerp(Fresh, float3(0.008, 0.005, 0.003), Hole);
""", "return saturate(max(Hole, Torn * 0.95));", "return 0.9;", "return 0.0;", """
float Slope = Torn * smoothstep(0.08, 0.22, D) * (1.0 - 0.6 * smoothstep(0.25, 0.5, D)) * 0.9;
float2 Side = float2(-Out.y, Out.x);
return normalize(float3(-Out * Slope + Side * (Fiber - 0.5) * 0.9 * Torn * (1.0 - Hole), 1.0));
"""),
    "M_BulletMarkEarth": ("""
float Rough = Noise.Value(P * 7.0 + 11.0) * 0.6 + Noise.Value(P * 17.0) * 0.4;
float Bowl = 1.0 - smoothstep(0.26, 0.52, D * (1.0 + 0.16 * Jag) + 0.28 * (Rough - 0.5));
float Crumbs = smoothstep(0.74, 0.84, Noise.Value(P * 19.0 + 5.0) + 0.14 * (1.0 - D)) * (1.0 - smoothstep(0.55, 0.95, D));
""", """
float3 Soil = lerp(float3(0.022, 0.014, 0.008), float3(0.095, 0.064, 0.038), Rough);
return Soil * lerp(0.45, 1.0, smoothstep(0.0, 0.40, D));
""", "return saturate(max(Bowl * 0.95, Crumbs * 0.85));", "return 1.0;", "return 0.0;", """
float Slope = Bowl * smoothstep(0.04, 0.32, D) * 0.55;
float2 Lumps = float2(Noise.Value(P * 12.0 + 31.0), Noise.Value(P * 12.0 + 57.0)) - 0.5;
return normalize(float3(-Out * Slope + Lumps * 0.55 * max(Bowl, Crumbs), 1.0));
"""),
}

# How squarely the surface drawn here faces the decal: 0 side-on, 1 from about 55 degrees. Position is relative to the camera.
FACING = """
float3 N = cross(ddx(Position), ddy(Position));
return smoothstep(0.35, 0.55, abs(dot(N, Axis)) / max(length(N) * length(Axis), 1e-8));
"""

assets = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary


def make(name, shape, color, opacity, roughness, metallic, normal):
    path = f"{PACKAGE}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        material = unreal.EditorAssetLibrary.load_asset(path)
        lib.delete_all_material_expressions(material)
    else:
        material = assets.create_asset(name, PACKAGE, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)

    def expression(cls, x, y, **properties):
        node = lib.create_material_expression(material, cls, x, y)
        for key, value in properties.items():
            node.set_editor_property(key, value)
        return node

    def connect(source, target, pin):
        if not lib.connect_material_expressions(source, "", target, pin):
            raise RuntimeError(f"{name}: couldn't connect {pin}")

    def custom(code, y, output, **sources):
        inputs = []
        for key in sources:
            item = unreal.CustomInput()
            item.set_editor_property("input_name", key)
            inputs.append(item)
        node = expression(unreal.MaterialExpressionCustom, -700, y, code=code, output_type=output, inputs=inputs)
        for key, source in sources.items():
            connect(source, node, key)
        return node

    uv = expression(unreal.MaterialExpressionTextureCoordinate, -1150, 100)
    position = expression(unreal.MaterialExpressionWorldPosition, -1400, 1050,
                          world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE)
    # Decals project along their local X. Their tangent space isn't set up, so only the local one can be used here.
    out = expression(unreal.MaterialExpressionConstant3Vector, -1400, 1200, constant=unreal.LinearColor(1.0, 0.0, 0.0, 0.0))
    axis = expression(unreal.MaterialExpressionTransform, -1150, 1200,
                      transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                      transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    connect(out, axis, "")
    facing = custom(FACING, 1050, FLOAT1, Position=position, Axis=axis)
    visible = expression(unreal.MaterialExpressionMultiply, -350, 250)
    connect(custom(SHAPE + shape + opacity, 200, FLOAT1, UV=uv), visible, "A")
    connect(facing, visible, "B")
    made = [(visible, unreal.MaterialProperty.MP_OPACITY)]
    for y, code, output, which in ((0, color, FLOAT3, unreal.MaterialProperty.MP_BASE_COLOR), (400, roughness, FLOAT1, unreal.MaterialProperty.MP_ROUGHNESS),
                                   (600, metallic, FLOAT1, unreal.MaterialProperty.MP_METALLIC), (800, normal, FLOAT3, unreal.MaterialProperty.MP_NORMAL)):
        made.append((custom(SHAPE + shape + code, y, output, UV=uv), which))
    for node, which in made:
        if not lib.connect_material_property(node, "", which):
            raise RuntimeError(f"{name}: couldn't connect {which}")
    lib.recompile_material(material)
    unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)


for mark, code in MARKS.items():
    make(mark, *code)
RESULT = f"Made {', '.join(MARKS)}"
unreal.log(RESULT)
RESULT
