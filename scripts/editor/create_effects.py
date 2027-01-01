"""Makes the Niagara effects in /Game/SweepSnipe/Effects, and their materials. Rerunning replaces them. See etc/design/effects.md.

- NS_BulletImpact: where a bullet hits stone or concrete: a few sparks, a glint and dust. User.Normal: out of the surface.
- NS_ImpactMetal, NS_ImpactWood, NS_ImpactEarth: the same on those: many sparks, splinters, and soil thrown up.
- NS_ShieldHit: a shield crackling where it's hit, while it holds. User.Normal: back along the shot.
- NS_ShieldBreak: the shield bursting off the whole body. At the middle of the body.
- NS_VentSpray: water thrown up as a vent throws someone. User.Direction: the way they go.
- NS_DrainFroth: foam, drops and mist over the pool at the bottom of a drain, for ever.

Nothing here may hide a player: what's big is faint, and what's bright is small and gone at once.

Run scripts/create-effects.ps1, which runs this in the editor twice: once to make them, and once to compile them (niagara_tools.py says why).
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import niagara_tools  # noqa: E402

FOLDER = "/Game/SweepSnipe/Effects"
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary


# ---- Materials: a particle's colour and opacity come with it, and ParticleRandom makes each different. ----

def sprite_material(name, blend, code, lit=False, fade=0.0):
    """code: HLSL for how much there is at P, -1..1 across the sprite. Seed is the particle's own, 0..1."""
    path = f"{FOLDER}/{name}"
    if eal.does_asset_exist(path):
        material = unreal.load_asset(path)
        lib.delete_all_material_expressions(material)
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("blend_mode", blend)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT if lit else unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("used_with_niagara_sprites", True)
    if lit:
        material.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)

    def node(cls, x, y, **properties):
        made = lib.create_material_expression(material, cls, x, y)
        for key, value in properties.items():
            made.set_editor_property(key, value)
        return made

    def connect(source, output, target, name):
        if not lib.connect_material_expressions(source, output, target, name):
            raise RuntimeError(f"{path}: couldn't connect {name}")

    def output(source, name, which):
        if not lib.connect_material_property(source, name, which):
            raise RuntimeError(f"{path}: couldn't connect {which}")

    uv, color = node(unreal.MaterialExpressionTextureCoordinate, -900, 0), node(unreal.MaterialExpressionParticleColor, -900, 250)
    seed = node(unreal.MaterialExpressionParticleRandom, -900, 120)
    inputs = []
    for key in ("UV", "Seed", "Opacity"):
        item = unreal.CustomInput()
        item.set_editor_property("input_name", key)
        inputs.append(item)
    amount = node(unreal.MaterialExpressionCustom, -550, 100, code="float2 P = UV * 2.0 - 1.0;\n" + code, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1, inputs=inputs)
    connect(uv, "", amount, "UV")
    connect(seed, "", amount, "Seed")
    connect(color, "A", amount, "Opacity")
    if fade:
        soft = node(unreal.MaterialExpressionDepthFade, -300, 100, fade_distance_default=fade)
        connect(amount, "", soft, "Opacity")
        amount = soft
    if blend == unreal.BlendMode.BLEND_ADDITIVE:
        glow = node(unreal.MaterialExpressionMultiply, -100, 0)
        connect(color, "", glow, "A")
        connect(amount, "", glow, "B")
        output(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    else:
        output(color, "", unreal.MaterialProperty.MP_BASE_COLOR if lit else unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        output(amount, "", unreal.MaterialProperty.MP_OPACITY)
    lib.recompile_material(material)
    if not eal.save_asset(path, only_if_is_dirty=False):
        raise RuntimeError(f"Couldn't save {path}")
    return f"{path}.{name}"


NOISE = """
struct FNoise
{
	float Hash(float2 Q) { return frac(sin(dot(Q, float2(127.1, 311.7))) * 43758.5453); }
	float Value(float2 Q)
	{
		float2 I = floor(Q), F = frac(Q);
		F = F * F * (3.0 - 2.0 * F);
		return lerp(lerp(Hash(I), Hash(I + float2(1, 0)), F.x), lerp(Hash(I + float2(0, 1)), Hash(I + float2(1, 1)), F.x), F.y);
	}
	float Cloud(float2 Q) { return 0.6 * Value(Q) + 0.28 * Value(Q * 2.2 + 5.2) + 0.12 * Value(Q * 4.7 + 1.7); }
} Noise;
"""


def make_materials():
    additive, translucent = unreal.BlendMode.BLEND_ADDITIVE, unreal.BlendMode.BLEND_TRANSLUCENT
    return {
        # A bright line.
        "Spark": sprite_material("M_FxSpark", additive, "float2 Edge = saturate(1.0 - P * P); return pow(Edge.x, 3.0) * Edge.y * Opacity;"),
        "Glow": sprite_material("M_FxGlow", additive, "return pow(saturate(1.0 - dot(P, P)), 2.5) * Opacity;"),
        # A ring that breaks up into arcs.
        "Ring": sprite_material("M_FxRing", additive, NOISE + """
            float R = length(P), Angle = atan2(P.y, P.x);
            float Arcs = Noise.Cloud(float2(Angle * 2.2 + Seed * 40.0, R * 3.0 + Seed * 17.0));
            float Band = smoothstep(0.66, 0.9, R) * smoothstep(1.0, 0.92, R);
            return Band * smoothstep(0.35, 0.75, Arcs) * Opacity;"""),
        # A soft billow, which takes the light of where it is.
        "Puff": sprite_material("M_FxPuff", translucent, NOISE + """
            float Edge = saturate(1.0 - dot(P, P));
            return smoothstep(0.1, 0.8, Edge * (0.3 + 1.3 * Noise.Cloud(P * 1.6 + Seed * 50.0))) * Opacity;""", lit=True, fade=25.0),
        # Water thrown up and torn into rags and beads, more so as it thins.
        "Splash": sprite_material("M_FxSplash", translucent, NOISE + """
            float Edge = saturate(1.0 - dot(P, P));
            float Rags = Noise.Cloud(P * 3.2 + Seed * 50.0) * 0.6 + Noise.Cloud(P * 8.5 + Seed * 91.0) * 0.4;
            return smoothstep(0.0, 0.22, Rags * sqrt(Edge) - lerp(0.66, 0.31, Opacity)) * saturate(Opacity * 1.6) * 0.9;""", lit=True, fade=15.0),
    }


# ---- What particles do ----

UNIT = "normalize(rand(float3(2, 2, 2)) - float3(1, 1, 1) + float3(0, 0, 0.0001))"  # Any way at all.


def moving(gravity, drag):
    """Two steps: the speed, then the place."""
    return [
        {"Particles.Velocity": f"(Particles.Velocity + float3(0, 0, {-gravity}) * Engine.DeltaTime) * exp(-{drag} * Engine.DeltaTime)"},
        {"Particles.Position": "Particles.Position + Particles.Velocity * Engine.DeltaTime"},
    ]


def riding(gravity, drag):
    """The same for what moves with the thing the effect is attached to, from Particles.Offset."""
    return [moving(gravity, drag)[0], {"Particles.Offset:vec3": "Particles.Offset + Particles.Velocity * Engine.DeltaTime"}, {"Particles.Position": "Engine.Owner.Position + Particles.Offset"}]


WITH_OWNER = {"Particles.Position": "Engine.Owner.Position"}


def fading(power=1.0):
    return {"Particles.Color": f"float4(Particles.Tint.rgb, Particles.Tint.a * pow(saturate(1.0 - Particles.NormalizedAge), {power}))"}


def growing(ease=0.5):
    return {"Particles.SpriteSize": f"float2(1, 1) * lerp(Particles.StartSize, Particles.EndSize, pow(saturate(Particles.NormalizedAge), {ease}))"}


STREAK = {"Alignment": "VelocityAligned", "bCastShadows": False}
FLAT = {"bCastShadows": False}


def effects(materials):
    spark, glow, ring, puff, splash = (materials[key] for key in ("Spark", "Glow", "Ring", "Puff", "Splash"))
    shield = "float3(0.55, 1.9, 1.75)"  # Pale green-blue: not a grenade's blue, nor either team's red or blue.

    def once(size, seconds, tint, grow=None):
        """What one sprite, standing where the effect is, starts with."""
        return {"Particles.Position": "Engine.Owner.Position", "Particles.Velocity": "float3(0, 0, 0)", "Particles.Lifetime": str(seconds), "Particles.Tint:color": tint,
                "Particles.StartSize": str(size), "Particles.EndSize": str(grow or size), "Particles.MaterialRandom": "rand(1.0)", "Particles.SpriteRotation": "rand(360.0)"}

    def sparks(count, fastest, longest):
        return dict(name="Sparks", burst=count, material=spark, renderer=STREAK, spawn=[
            {"Particles.Position": "Engine.Owner.Position + User.Normal * 1.5",
             "Particles.Velocity": f"normalize(User.Normal + {UNIT} * 0.85) * lerp(140.0, {fastest}, pow(rand(1.0), 2.0))",
             "Particles.Lifetime": f"lerp(0.1, {longest}, rand(1.0))",
             "Particles.Tint:color": "float4(float3(9, 4.2, 1.3) * lerp(0.5, 1.3, rand(1.0)), 1)",
             "Particles.Width": "lerp(0.35, 0.8, rand(1.0))"}],
            update=moving(980, 3.5) + [fading(0.6), {"Particles.SpriteSize": "float2(Particles.Width, clamp(length(Particles.Velocity) * 0.018, 0.8, 12.0))"}])

    def dust(count, color, opacity, largest=34.0):
        return dict(name="Dust", burst=count, material=puff, renderer=FLAT, spawn=[
            {"Particles.Position": "Engine.Owner.Position + User.Normal * 3.0",
             "Particles.Velocity": f"(User.Normal + {UNIT} * 0.6) * lerp(30.0, 170.0, rand(1.0))",
             "Particles.Lifetime": "lerp(0.35, 0.8, rand(1.0))", "Particles.Tint:color": f"float4({color} * lerp(0.8, 1.15, rand(1.0)), {opacity})",
             "Particles.StartSize": "lerp(4.0, 8.0, rand(1.0))", "Particles.EndSize": f"lerp(18.0, {largest}, rand(1.0))",
             "Particles.MaterialRandom": "rand(1.0)", "Particles.SpriteRotation": "rand(360.0)"}],
            update=moving(-15, 5.0) + [growing(), fading(1.4)])

    def bits(count, color, width, length, fastest):
        """What's knocked out, and falls."""
        return dict(name="Bits", burst=count, material=puff, renderer=STREAK, spawn=[
            {"Particles.Position": "Engine.Owner.Position + User.Normal * 2.0",
             "Particles.Velocity": f"normalize(User.Normal + {UNIT} * 0.75) * lerp(90.0, {fastest}, rand(1.0))",
             "Particles.Lifetime": "lerp(0.3, 0.65, rand(1.0))", "Particles.Tint:color": f"float4({color} * lerp(0.6, 1.2, rand(1.0)), 1)",
             "Particles.Width": f"lerp({0.5 * width}, {width}, rand(1.0))", "Particles.Long": f"lerp({0.4 * length}, {length}, rand(1.0))", "Particles.MaterialRandom": "rand(1.0)"}],
            update=moving(980, 1.2) + [fading(0.4), {"Particles.SpriteSize": "float2(Particles.Width, Particles.Long)"}])

    # Where a bullet hits: what it's made of (ESurface) shows in what comes off it.
    yield "NS_BulletImpact", {"Normal": "vec3"}, [
        dict(name="Glint", burst=1, material=glow, renderer=FLAT, spawn=once(5, 0.05, "float4(9, 6, 3, 1)", 13), update=[growing(), fading()]),
        sparks(7, 800.0, 0.3), dust(8, "float3(0.42, 0.4, 0.37)", 0.45)]
    yield "NS_ImpactMetal", {"Normal": "vec3"}, [
        dict(name="Glint", burst=1, material=glow, renderer=FLAT, spawn=once(7, 0.06, "float4(12, 8, 4, 1)", 20), update=[growing(), fading()]),
        sparks(28, 1250.0, 0.5), dust(2, "float3(0.3, 0.3, 0.31)", 0.18, 24.0)]
    yield "NS_ImpactWood", {"Normal": "vec3"}, [bits(14, "float3(0.5, 0.33, 0.17)", 1.6, 9.0, 480.0), dust(5, "float3(0.45, 0.35, 0.24)", 0.35, 28.0)]
    yield "NS_ImpactEarth", {"Normal": "vec3"}, [bits(28, "float3(0.1, 0.07, 0.04)", 6.0, 7.5, 430.0), dust(8, "float3(0.24, 0.185, 0.125)", 0.45)]

    yield "NS_ShieldHit", {"Normal": "vec3"}, [
        dict(name="Ring", burst=2, material=ring, renderer=FLAT, spawn=once(14, "lerp(0.16, 0.26, rand(1.0))", f"float4({shield} * 1.6, 1)", 58), update=[WITH_OWNER, growing(), fading(1.3)]),
        dict(name="Glint", burst=1, material=glow, renderer=FLAT, spawn=once(10, 0.08, f"float4({shield} * 3.0, 1)", 26), update=[WITH_OWNER, growing(), fading()]),
        # Along the shield rather than off it.
        dict(name="Arcs", burst=12, material=spark, renderer=STREAK, spawn=[
            {"Particles.Heading:vec3": UNIT},
            {"Particles.Offset:vec3": "User.Normal * 2.0",
             "Particles.Velocity": "normalize(Particles.Heading - User.Normal * dot(Particles.Heading, User.Normal) * 0.8) * lerp(90.0, 330.0, rand(1.0))",
             "Particles.Lifetime": "lerp(0.1, 0.26, rand(1.0))", "Particles.Tint:color": f"float4({shield} * lerp(1.5, 3.5, rand(1.0)), 1)", "Particles.Width": "lerp(0.5, 1.1, rand(1.0))"}],
            update=riding(0, 6.0) + [fading(0.7), {"Particles.SpriteSize": "float2(Particles.Width, clamp(length(Particles.Velocity) * 0.04, 1.5, 11.0))"}]),
    ]

    yield "NS_ShieldBreak", {}, [
        dict(name="Ring", burst=3, material=ring, renderer=FLAT, spawn=once(60, "lerp(0.24, 0.4, rand(1.0))", f"float4({shield} * 1.5, 1)", 210), update=[WITH_OWNER, growing(0.4), fading(1.5)]),
        # Off the body: a column about as tall and wide as one.
        dict(name="Shards", burst=46, material=spark, renderer=STREAK, spawn=[
            {"Particles.Turn": "rand(6.2832)"},
            {"Particles.Heading:vec3": "float3(cos(Particles.Turn), sin(Particles.Turn), 0)"},
            {"Particles.Offset:vec3": "Particles.Heading * 30.0 + float3(0, 0, lerp(-80.0, 80.0, rand(1.0)))",
             "Particles.Velocity": f"(Particles.Heading + {UNIT} * 0.5) * lerp(110.0, 520.0, rand(1.0))",
             "Particles.Lifetime": "lerp(0.2, 0.55, rand(1.0))", "Particles.Tint:color": f"float4({shield} * lerp(1.5, 4.0, rand(1.0)), 1)", "Particles.Width": "lerp(0.7, 1.8, rand(1.0))"}],
            update=riding(300, 4.0) + [fading(0.8), {"Particles.SpriteSize": "float2(Particles.Width, clamp(length(Particles.Velocity) * 0.035, 2.0, 16.0))"}]),
    ]

    yield "NS_VentSpray", {"Direction": "vec3"}, [
        dict(name="Drops", burst=190, material=puff, renderer=STREAK, spawn=[
            {"Particles.Turn": "rand(6.2832)"},
            {"Particles.Position": "Engine.Owner.Position + float3(cos(Particles.Turn), sin(Particles.Turn), 0) * sqrt(rand(1.0)) * 75.0",
             "Particles.Velocity": f"(normalize(User.Direction + float3(0, 0, 0.5)) + {UNIT} * 0.28) * lerp(350.0, 1250.0, rand(1.0))",
             "Particles.Lifetime": "lerp(0.5, 1.3, rand(1.0))", "Particles.Tint:color": "float4(0.95, 0.97, 1.0, 1.0)", "Particles.Width": "lerp(2.0, 6.5, pow(rand(1.0), 2.0))", "Particles.MaterialRandom": "rand(1.0)"}],
            update=moving(980, 0.6) + [fading(0.8), {"Particles.SpriteSize": "float2(Particles.Width, Particles.Width + clamp(length(Particles.Velocity) * 0.045, 0.0, 48.0))"}]),
        # Faint, as someone is in the middle of it.
        dict(name="Mist", burst=12, material=puff, renderer=FLAT, spawn=[
            {"Particles.Turn": "rand(6.2832)"},
            {"Particles.Position": "Engine.Owner.Position + float3(cos(Particles.Turn), sin(Particles.Turn), 0) * 60.0",
             "Particles.Velocity": "float3(cos(Particles.Turn) * 120.0, sin(Particles.Turn) * 120.0, lerp(60.0, 420.0, rand(1.0)))",
             "Particles.Lifetime": "lerp(0.7, 1.5, rand(1.0))", "Particles.Tint:color": "float4(0.9, 0.93, 0.97, 0.24)",
             "Particles.StartSize": "lerp(50.0, 90.0, rand(1.0))", "Particles.EndSize": "lerp(190.0, 300.0, rand(1.0))", "Particles.MaterialRandom": "rand(1.0)", "Particles.SpriteRotation": "rand(360.0)"}],
            update=moving(40, 2.0) + [growing(), fading(1.3)]),
    ]

    # At the level of the pool, 17 m under the walkway. Nothing gets up to where people stand.
    round_it = "float3(cos(Particles.Turn), sin(Particles.Turn), 0)"
    yield "NS_DrainFroth", {}, [
        # Heaps of foam thrown up where the falls land, round the edge.
        dict(name="Froth", rate=150.0, material=splash, renderer=FLAT, spawn=[
            {"Particles.Turn": "rand(6.2832)"},
            {"Particles.Position": f"Engine.Owner.Position + {round_it} * lerp(330.0, 630.0, sqrt(rand(1.0))) + float3(0, 0, -30)",
             "Particles.Velocity": f"{round_it} * lerp(-130.0, 20.0, rand(1.0)) + float3(0, 0, lerp(260.0, 620.0, rand(1.0)))",
             "Particles.Lifetime": "lerp(1.1, 1.9, rand(1.0))", "Particles.Tint:color": "float4(float3(0.94, 0.98, 1.0) * lerp(0.55, 1.0, rand(1.0)), 0.95)",
             "Particles.StartSize": "lerp(50.0, 110.0, rand(1.0))", "Particles.EndSize": "lerp(140.0, 300.0, rand(1.0))", "Particles.MaterialRandom": "rand(1.0)", "Particles.SpriteRotation": "rand(360.0)"}],
            update=moving(430, 0.5) + [growing(0.7), {"Particles.Color": "float4(Particles.Tint.rgb, Particles.Tint.a * pow(sin(saturate(Particles.NormalizedAge) * 3.14159), 0.7))"}]),
        dict(name="Drops", rate=320.0, material=puff, renderer=STREAK, spawn=[
            {"Particles.Turn": "rand(6.2832)"},
            {"Particles.Position": f"Engine.Owner.Position + {round_it} * lerp(250.0, 610.0, sqrt(rand(1.0)))",
             "Particles.Velocity": f"{round_it} * lerp(-260.0, 60.0, rand(1.0)) + float3(0, 0, lerp(400.0, 950.0, rand(1.0)))",
             "Particles.Lifetime": "lerp(0.6, 1.3, rand(1.0))", "Particles.Tint:color": "float4(0.95, 0.98, 1.0, 0.95)", "Particles.Width": "lerp(5.0, 15.0, pow(rand(1.0), 2.0))", "Particles.MaterialRandom": "rand(1.0)"}],
            update=moving(980, 0.3) + [fading(0.6), {"Particles.SpriteSize": "float2(Particles.Width, Particles.Width + clamp(length(Particles.Velocity) * 0.04, 0.0, 34.0))"}]),
        # Rolls up the shaft and is gone below the rim.
        dict(name="Mist", rate=6.0, material=puff, renderer=FLAT, spawn=[
            {"Particles.Turn": "rand(6.2832)"},
            {"Particles.Position": f"Engine.Owner.Position + {round_it} * sqrt(rand(1.0)) * 480.0 + float3(0, 0, 60)",
             "Particles.Velocity": "float3(rand(50.0) - 25.0, rand(50.0) - 25.0, lerp(90.0, 165.0, rand(1.0)))",
             "Particles.Lifetime": "lerp(5.0, 7.5, rand(1.0))", "Particles.Tint:color": "float4(0.95, 0.98, 1.0, 0.15)",
             "Particles.StartSize": "lerp(260.0, 400.0, rand(1.0))", "Particles.EndSize": "lerp(650.0, 900.0, rand(1.0))", "Particles.MaterialRandom": "rand(1.0)", "Particles.SpriteRotation": "rand(360.0)"}],
            update=moving(0, 0.05) + [growing(1.0), {"Particles.Color": "float4(Particles.Tint.rgb, Particles.Tint.a * sin(saturate(Particles.NormalizedAge) * 3.14159))"}]),
    ]


def make():
    for _ in range(20):  # The plugin registers its tools as the editor starts.
        yield
    materials = make_materials()
    for name, user, emitters in effects(materials):
        yield from niagara_tools.create_system(FOLDER, name, user, emitters)


niagara_tools.run(niagara_tools.compile_systems(FOLDER, ("NS_DrainFroth",)) if "-CompileEffects" in unreal.SystemLibrary.get_command_line() else make())
