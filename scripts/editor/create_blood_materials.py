"""Creates the blood materials in /Game/SweepSnipe/Effects, all drawn from UV 0..1 without textures.

M_BloodDrop: the wet, dark red surface of a flying drop.
M_BloodMist: the soft, ragged puff at a hit, on a sprite. Parameters: Seed, Opacity, Size (scalars; Size is the share of the sprite it fills).
M_BloodStain: the decal a drop leaves, a blot with specks thrown around it. Parameter: Seed (scalar).
No logic: C++ (Effects/Blood.cpp) places, sizes and fades them.
Run in the editor's Python (e.g. through unreal-mcp). Rerunning rebuilds the assets in place.
"""
import unreal

PACKAGE = "/Game/SweepSnipe/Effects"
BLOOD = unreal.LinearColor(0.16, 0.002, 0.002, 1.0)
MIST = unreal.LinearColor(0.3, 0.004, 0.004, 1.0)
STAIN = unreal.LinearColor(0.09, 0.002, 0.002, 1.0)

# A soft ball worn ragged by a few waves that differ with the seed.
MIST_HLSL = """
float2 P = (UV * 2.0 - 1.0) / max(Size, 0.01);
float2 Q = P * 3.0 + Seed;
float Wave = sin(Q.x * 1.7 + sin(Q.y * 2.3)) * 0.5 + sin(Q.y * 3.1 + sin(Q.x * 2.9)) * 0.3 + sin((Q.x + Q.y) * 5.3) * 0.2;
return saturate((1.0 - length(P)) * 2.2 + Wave * 0.35 - 0.15) * (1.0 - smoothstep(0.6, 1.0, length(P))) * Opacity;
"""

# A lumpy blot in the middle, and round specks scattered about it, smaller the further out.
STAIN_HLSL = """
float2 P = UV * 2.0 - 1.0;
float D = length(P);
float A = atan2(P.y, P.x);
float Lumps = sin(A * 3.0 + Seed) * 0.45 + sin(A * 5.0 + Seed * 2.3) * 0.35 + sin(A * 11.0 + Seed * 3.7) * 0.20;
float Radius = 0.36 * (1.0 + 0.38 * Lumps);
float Blood = 1.0 - smoothstep(Radius - 0.03, Radius + 0.03, D);
for (int I = 0; I < 12; ++I)
{
    float3 R = frac(sin((Seed + I * 7.13) * float3(12.9898, 78.233, 37.719)) * 43758.5453);
    float Out = lerp(0.42, 0.88, R.x);
    float Size = lerp(0.09, 0.025, R.x) * lerp(0.6, 1.3, R.y);
    float2 Center = Out * float2(cos(R.z * 6.2832), sin(R.z * 6.2832));
    Blood = max(Blood, 1.0 - smoothstep(Size - 0.02, Size + 0.02, length(P - Center)));
}
return Blood * 0.95;
"""

FACING_HLSL = """
float3 N = cross(ddx(Position), ddy(Position));
return smoothstep(0.35, 0.55, abs(dot(N, Axis)) / max(length(N) * length(Axis), 1e-8));
"""

assets = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
FLOAT1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1


class Builder:
    """One material: made if missing, emptied if not."""

    def __init__(self, name, **properties):
        self.path = f"{PACKAGE}/{name}"
        if unreal.EditorAssetLibrary.does_asset_exist(self.path):
            self.material = unreal.EditorAssetLibrary.load_asset(self.path)
            lib.delete_all_material_expressions(self.material)
        else:
            self.material = assets.create_asset(name, PACKAGE, unreal.Material, unreal.MaterialFactoryNew())
        for key, value in properties.items():
            self.material.set_editor_property(key, value)
        self.y = 0

    def node(self, cls, **properties):
        self.y += 150
        node = lib.create_material_expression(self.material, cls, -600, self.y)
        for key, value in properties.items():
            node.set_editor_property(key, value)
        return node

    def custom(self, code, description, **sources):
        inputs = []
        for name in sources:
            item = unreal.CustomInput()
            item.set_editor_property("input_name", name)
            inputs.append(item)
        node = self.node(unreal.MaterialExpressionCustom, code=code, description=description, output_type=FLOAT1, inputs=inputs)
        for name, source in sources.items():
            self.connect(source, node, name)
        return node

    def scalar(self, name, value):
        return self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=value)

    def connect(self, source, target, pin):
        if not lib.connect_material_expressions(source, "", target, pin):
            raise RuntimeError(f"{self.path}: couldn't connect {pin}")

    def output(self, source, prop):
        if not lib.connect_material_property(source, "", prop):
            raise RuntimeError(f"{self.path}: couldn't connect {prop}")

    def surface(self, color, roughness):
        self.output(self.node(unreal.MaterialExpressionConstant3Vector, constant=color), unreal.MaterialProperty.MP_BASE_COLOR)
        self.output(self.node(unreal.MaterialExpressionConstant, r=roughness), unreal.MaterialProperty.MP_ROUGHNESS)

    def save(self):
        lib.recompile_material(self.material)
        if not unreal.EditorAssetLibrary.save_asset(self.path, only_if_is_dirty=False):
            raise RuntimeError(f"{self.path}: couldn't save")


drop = Builder("M_BloodDrop", used_with_instanced_static_meshes=True)
drop.surface(BLOOD, 0.2)
drop.save()

mist = Builder("M_BloodMist", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True)
mist.surface(MIST, 1.0)
mist.output(mist.custom(MIST_HLSL, "Blood mist", UV=mist.node(unreal.MaterialExpressionTextureCoordinate),
                        Seed=mist.scalar("Seed", 0.0), Opacity=mist.scalar("Opacity", 0.8), Size=mist.scalar("Size", 1.0)), unreal.MaterialProperty.MP_OPACITY)
mist.save()

stain = Builder("M_BloodStain", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, material_domain=unreal.MaterialDomain.MD_DEFERRED_DECAL)
stain.surface(STAIN, 0.3)
blot = stain.custom(STAIN_HLSL, "Blood stain", UV=stain.node(unreal.MaterialExpressionTextureCoordinate), Seed=stain.scalar("Seed", 0.0))
# Decals project along their local X. Their tangent space isn't set up, so only the local one can be used here.
axis = stain.node(unreal.MaterialExpressionTransform,
                  transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                  transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
stain.connect(stain.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(1.0, 0.0, 0.0, 0.0)), axis, "")
position = stain.node(unreal.MaterialExpressionWorldPosition,
                      world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE)
visible = stain.node(unreal.MaterialExpressionMultiply)
stain.connect(blot, visible, "A")
stain.connect(stain.custom(FACING_HLSL, "Facing the decal", Position=position, Axis=axis), visible, "B")
stain.output(visible, unreal.MaterialProperty.MP_OPACITY)
stain.save()

RESULT = f"Blood materials created in {PACKAGE}"
unreal.log(RESULT)
RESULT
