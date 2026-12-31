"""What the weapon models (create_rifle.py, create_launcher.py) are built with: solid shapes, one atlas, baking and export.

Points are (x, y, z) in Unreal's axes and centimetres: +X forward, +Y right, +Z up. Blender is right-handed, so Y flips on
the way in. Importing this empties the scene. Set piece to file the parts that follow under another moving piece.
"""

import math
import os
import traceback

import bmesh
import bpy
from mathutils import Matrix, Vector

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version = 0  # No .blend1 backups.
scene = bpy.context.scene
parts = []
unwrapped = []  # Parts with their own 0..1 UVs, left out of the texture atlas.
piece = 0
MATERIALS = {}


def add_materials(slots):
    """slots: (name, colour, metallic, roughness)."""
    for slot, color, metallic, roughness in slots:
        material = bpy.data.materials.new(slot)
        material.use_nodes = True
        shader = next(n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
        shader.inputs["Base Color"].default_value = (*color, 1)
        shader.inputs["Metallic"].default_value = metallic
        shader.inputs["Roughness"].default_value = roughness
        MATERIALS[slot] = material


# ---- Building blocks ----

def mesh_object(verts, faces):
    mesh = bpy.data.meshes.new("part")
    mesh.from_pydata([(x, -y, z) for x, y, z in verts], [], faces)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("part", mesh)
    scene.collection.objects.link(obj)
    return obj


def bake_modifiers(obj):
    bpy.context.view_layer.update()
    mesh = bpy.data.meshes.new_from_object(obj.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    obj.modifiers.clear()
    obj.data = mesh


def finish(obj, slot, bevel=0.0, cuts=(), segments=2, smooth_angle=35):
    """Subtracts the cutters, rounds the edges, sets the shading and files the part under its material and the current piece."""
    for cutter in cuts:
        mod = obj.modifiers.new("cut", "BOOLEAN")
        mod.operation = "DIFFERENCE"
        mod.solver = "EXACT"
        mod.object = cutter
    if cuts:
        bake_modifiers(obj)
        for cutter in cuts:
            bpy.data.objects.remove(cutter)
        bm = bmesh.new()
        bm.from_mesh(obj.data)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)
        bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(0.5), verts=bm.verts, edges=bm.edges)
        bm.to_mesh(obj.data)
        bm.free()
    if bevel > 0:
        mod = obj.modifiers.new("bevel", "BEVEL")
        mod.width = bevel
        mod.segments = segments
        mod.limit_method = "ANGLE"
        mod.angle_limit = math.radians(32)
        mod.use_clamp_overlap = True
        mod.face_strength_mode = "FSTR_ALL"  # So that flat faces, not bevels, set the normals and stay flat.
        bake_modifiers(obj)
    bm = bmesh.new()  # Slivers left by the cuts and bevels have no usable normals.
    bm.from_mesh(obj.data)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
    bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=2e-3)
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.shade_smooth()
    obj.data.set_sharp_from_angle(angle=math.radians(smooth_angle))
    mod = obj.modifiers.new("normals", "WEIGHTED_NORMAL")
    mod.keep_sharp = True
    mod.use_face_influence = bevel > 0
    bake_modifiers(obj)
    obj.data.materials.clear()
    obj.data.materials.append(MATERIALS[slot])
    for polygon in obj.data.polygons:
        polygon.material_index = 0
    layer = obj.data.attributes.new("piece", "INT", "POINT")
    layer.data.foreach_set("value", [piece] * len(obj.data.vertices))
    bm = bmesh.new()  # A hole would show the inside of the far wall.
    bm.from_mesh(obj.data)
    open_edges = [e for e in bm.edges if len(e.link_faces) != 2]
    if open_edges and slot != "Marking":  # Lettering has no back.
        caller = next(f for f in traceback.extract_stack()[::-1] if not f.filename.endswith("gun_parts.py"))
        print(f"OPEN: line {caller.lineno}: {len(open_edges)} open edges near {tuple(round(c, 1) for c in open_edges[0].verts[0].co)}")
    bm.free()
    parts.append(obj)
    return obj


def loft(rings, close=True):
    """A closed solid through rings of points that all have the same count."""
    count = len(rings[0])
    verts = [p for ring in rings for p in ring]
    faces = []
    for r in range(len(rings) - 1):
        for i in range(count):
            j = (i + 1) % count
            faces.append((r * count + i, r * count + j, (r + 1) * count + j, (r + 1) * count + i))
    if close:
        faces.append(tuple(range(count)))
        faces.append(tuple((len(rings) - 1) * count + i for i in range(count)))
    return mesh_object(verts, faces)


def box(x, y, z):
    return loft([[(cx, y[0], z[0]), (cx, y[1], z[0]), (cx, y[1], z[1]), (cx, y[0], z[1])] for cx in x])


def side(profile, y):
    """A side-view outline [(x, z)] extruded across Y."""
    return loft([[(px, cy, pz) for px, pz in profile] for cy in y])


def section(profile, x):
    """A cross-section [(y, z)] extruded along X."""
    return loft([[(cx, py, pz) for py, pz in profile] for cx in x])


def symmetric(half):
    """Mirrors the right half [(y, z)] of a cross-section, listed bottom to top."""
    return half + [(-y, z) for y, z in reversed(half)]


def on_axis(axis, center, along, radius, angle):
    c, s = radius * math.cos(angle), radius * math.sin(angle)
    offset = {"x": (along, c, s), "y": (c, along, s), "z": (c, s, along)}[axis]
    return tuple(a + b for a, b in zip(center, offset))


def lathe(profile, axis="x", center=(0, 0, 0), segments=64, closed=False):
    """Turns [(along, radius)] around an axis. closed joins the last point to the first (a tube wall)."""
    rings = [[on_axis(axis, center, a, max(r, 1e-6), 2 * math.pi * i / segments) for i in range(segments)] for a, r in profile]
    if closed:
        return loft(rings + [rings[0]], close=False)
    return loft(rings)


def rod(axis, along, radius, center=(0, 0, 0), chamfer=0.1, segments=40):
    a, b = along
    c = min(chamfer, radius * 0.5, (b - a) * 0.45)
    if c <= 0:
        return lathe([(a, radius), (b, radius)], axis, center, segments)
    return lathe([(a, radius - c), (a + c, radius), (b - c, radius), (b, radius - c)], axis, center, segments)


def knurled(axis, along, radius, center=(0, 0, 0), ribs=36, depth=0.09, chamfer=0.12):
    """A grip ring with straight ribs."""
    a, b = along
    rings = []
    for at, inset in ((a, chamfer), (a + chamfer, 0), (b - chamfer, 0), (b, chamfer)):
        ring = []
        for i in range(ribs * 4):
            r = radius - inset - (depth if i % 4 >= 2 else 0)
            ring.append(on_axis(axis, center, at, r, 2 * math.pi * i / (ribs * 4)))
        rings.append(ring)
    return loft(rings)


def tube(points, radius, segments=14, steps=10):
    """A cable through the points (Catmull-Rom)."""
    pts = [Vector(p) for p in points]
    pts = [2 * pts[0] - pts[1]] + pts + [2 * pts[-1] - pts[-2]]
    path = []
    for i in range(1, len(pts) - 2):
        p0, p1, p2, p3 = pts[i - 1:i + 3]
        for s in range(steps):
            t = s / steps
            path.append(0.5 * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (3 * p1 - p0 - 3 * p2 + p3) * t ** 3))
    path.append(pts[-2])
    rings = []
    up = None
    for i, p in enumerate(path):
        forward = (path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]).normalized()
        up = forward.orthogonal() if up is None else (up - forward * up.dot(forward))
        up.normalize()
        right = forward.cross(up)
        rings.append([tuple(p + radius * (math.cos(a) * up + math.sin(a) * right)) for a in (2 * math.pi * k / segments for k in range(segments))])
    return loft(rings)


def screw(axis, center, facing=1, radius=0.42, slot="Metal"):
    """A socket-head screw: center is where the head meets the surface."""
    head = rod(axis, sorted((-0.3 * facing, 0.16 * facing)), radius, center, 0.06, 24)
    socket = rod(axis, sorted((0.0, 0.5 * facing)), radius * 0.5, center, 0, 6)
    finish(head, slot, 0, [socket])


def hexagon_slot(x, z, half_height, y):
    """A long slot with pointed ends, cut across Y."""
    h = half_height
    return side([(x[0], z), (x[0] + h, z - h), (x[1] - h, z - h), (x[1], z), (x[1] - h, z + h), (x[0] + h, z + h)], y)


def rounded(half_width, z, corner, steps=5):
    """A rounded rectangle cross-section."""
    points = []
    for cy, cz, start in ((half_width - corner, z[0] + corner, -90), (half_width - corner, z[1] - corner, 0),
                          (-half_width + corner, z[1] - corner, 90), (-half_width + corner, z[0] + corner, 180)):
        for i in range(steps + 1):
            a = math.radians(start + 90 * i / steps)
            points.append((cy + corner * math.cos(a), cz + corner * math.sin(a)))
    return points


def lens(x, radius, bulge, facing, y=0.0, z=0.0, segments=64, rings=14):
    """A domed glass disc facing +X or -X. UVs are the disc as seen from the front, 0..1."""
    sphere = (radius * radius + bulge * bulge) / (2 * bulge)
    verts = [(x + facing * bulge, y, z)]
    for r in range(1, rings + 1):
        d = radius * r / rings
        depth = math.sqrt(sphere * sphere - d * d) - (sphere - bulge)
        verts += [(x + facing * depth, y + d * math.cos(a), z + d * math.sin(a)) for a in (2 * math.pi * i / segments for i in range(segments))]
    faces = [(0, 1 + i, 1 + (i + 1) % segments) for i in range(segments)]
    for r in range(rings - 1):
        a, b = 1 + r * segments, 1 + (r + 1) * segments
        faces += [(a + i, b + i, b + (i + 1) % segments, a + (i + 1) % segments) for i in range(segments)]
    obj = mesh_object(verts, faces)
    mesh = obj.data
    if sum(p.normal.x for p in mesh.polygons) * facing < 0:
        mesh.flip_normals()
    uv = mesh.uv_layers.new(name="UVMap")
    for loop in mesh.loops:
        p = mesh.vertices[loop.vertex_index].co
        uv.data[loop.index].uv = (0.5 + 0.5 * (-p.y - y) / radius, 0.5 + 0.5 * (p.z - z) / radius)
    mesh.shade_smooth()
    mesh.materials.append(MATERIALS["Lens"])
    unwrapped.append(obj)


def text(body, size, x, z, y, left_side=True):
    """Flat lettering standing just proud of the receiver's side."""
    curve = bpy.data.curves.new("text", "FONT")
    curve.body = body
    curve.size = size
    curve.extrude = 0.015
    curve.resolution_u = 3
    obj = bpy.data.objects.new("text", curve)
    scene.collection.objects.link(obj)
    # From the left (-Y in Unreal, +Y in Blender) the muzzle is on the viewer's left, so the text runs toward -X.
    obj.matrix_world = Matrix(((-1, 0, 0, x), (0, 0, 1, -y), (0, 1, 0, z), (0, 0, 0, 1)))
    bpy.context.view_layer.update()
    mesh = bpy.data.meshes.new_from_object(obj.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    mesh.transform(obj.matrix_world)
    bpy.data.objects.remove(obj)
    result = bpy.data.objects.new("text", mesh)
    scene.collection.objects.link(result)
    finish(result, "Marking")


# ---- One mesh, one atlas ----

def join(objects, name):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.join()
    objects[0].name = name
    return objects[0]


def unwrap(gun):
    """One atlas for everything filed in parts."""
    while gun.data.uv_layers:
        gun.data.uv_layers.remove(gun.data.uv_layers[0])
    gun.data.uv_layers.new(name="UVMap")
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.0, area_weight=0.0)
    bpy.ops.uv.average_islands_scale()
    bpy.ops.uv.pack_islands(rotate=True, margin_method="FRACTION", margin=0.0008)
    bpy.ops.object.mode_set(mode="OBJECT")


def bake(gun, prefix, folder, size):
    """Bakes <prefix>_Mask.png (R ambient occlusion, G edge wear, B grain) and <prefix>_Normal.png (surface grain, OpenGL green)."""
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 48
    try:
        prefs = bpy.context.preferences.addons["cycles"].preferences
        prefs.compute_device_type = "OPTIX"
        prefs.get_devices()
        for device in prefs.devices:
            device.use = device.type == "OPTIX"
        scene.cycles.device = "GPU"
    except Exception as error:
        print("Baking on the CPU:", error)
    scene.render.bake.margin = 8

    # Apart, so what one piece hides on another isn't baked black: it shows once they move.
    spread_pieces(gun, 1)
    originals = list(gun.data.materials)
    for kind in ("Mask", "Normal"):
        image = bpy.data.images.new(f"{prefix}_{kind}", size, size, alpha=False)
        image.colorspace_settings.name = "Non-Color"
        for index, original in enumerate(originals):
            material = bpy.data.materials.new("bake")
            material.use_nodes = True
            tree = material.node_tree
            tree.nodes.clear()
            new = lambda t, **kw: (lambda n: [setattr(n, k, v) for k, v in kw.items()] and n or n)(tree.nodes.new(t))
            link = tree.links.new
            output = new("ShaderNodeOutputMaterial")
            target = new("ShaderNodeTexImage", image=image)
            tree.nodes.active = target
            coords = new("ShaderNodeTexCoord")
            if kind == "Mask":
                ao = new("ShaderNodeAmbientOcclusion", samples=16)
                ao.inputs["Distance"].default_value = 4.0
                # Edges: where the normal averaged over a small radius disagrees with the surface.
                bevel = new("ShaderNodeBevel", samples=16)
                bevel.inputs["Radius"].default_value = 0.22
                geometry = new("ShaderNodeNewGeometry")
                dot = new("ShaderNodeVectorMath", operation="DOT_PRODUCT")
                link(bevel.outputs[0], dot.inputs[0])
                link(geometry.outputs["Normal"], dot.inputs[1])
                edge = new("ShaderNodeMapRange")
                edge.inputs["From Min"].default_value = 0.995
                edge.inputs["From Max"].default_value = 0.90
                link(dot.outputs["Value"], edge.inputs["Value"])
                convex = new("ShaderNodeMapRange")  # Inside corners are occluded and don't wear.
                convex.inputs["From Min"].default_value = 0.55
                convex.inputs["From Max"].default_value = 0.85
                link(ao.outputs["AO"], convex.inputs["Value"])
                worn = new("ShaderNodeMath", operation="MULTIPLY")
                link(edge.outputs["Result"], worn.inputs[0])
                link(convex.outputs["Result"], worn.inputs[1])
                noise = new("ShaderNodeTexNoise")
                noise.inputs["Scale"].default_value = 0.35
                noise.inputs["Detail"].default_value = 9.0
                noise.inputs["Roughness"].default_value = 0.65
                link(coords.outputs["Object"], noise.inputs["Vector"])
                combine = new("ShaderNodeCombineColor")
                link(ao.outputs["AO"], combine.inputs[0])
                link(worn.outputs["Value"], combine.inputs[1])
                link(noise.outputs[0], combine.inputs[2])
                emission = new("ShaderNodeEmission")
                link(combine.outputs[0], emission.inputs["Color"])
                link(emission.outputs[0], output.inputs["Surface"])
            else:
                shader = new("ShaderNodeBsdfDiffuse")
                bump = new("ShaderNodeBump")
                grain = {"Polymer": (13.0, 0.010), "Body": (14.0, 0.006), "Optic": (14.0, 0.006), "Metal": (16.0, 0.003)}.get(original.name)
                if grain:
                    texture = new("ShaderNodeTexVoronoi" if original.name == "Polymer" else "ShaderNodeTexNoise")
                    texture.inputs["Scale"].default_value = grain[0]
                    link(coords.outputs["Object"], texture.inputs["Vector"])
                    bump.inputs["Distance"].default_value = grain[1]
                    link(texture.outputs[0], bump.inputs["Height"])
                    link(bump.outputs[0], shader.inputs["Normal"])
                link(shader.outputs[0], output.inputs["Surface"])
            gun.data.materials[index] = material
        bpy.ops.object.select_all(action="DESELECT")
        gun.select_set(True)
        bpy.context.view_layer.objects.active = gun
        bpy.ops.object.bake(type="EMIT" if kind == "Mask" else "NORMAL")
        image.filepath_raw = os.path.join(folder, f"{prefix}_{kind}.png")
        image.file_format = "PNG"
        image.save()
    for index, original in enumerate(originals):
        gun.data.materials[index] = original
    spread_pieces(gun, -1)


def spread_pieces(gun, direction):
    pieces = gun.data.attributes["piece"].data
    for vertex in gun.data.vertices:
        vertex.co.y += direction * 100 * pieces[vertex.index].value
    gun.data.update()


def complete(gun, name):
    """The gun with its unwrapped parts, without the last few zero-area slivers."""
    gun = join([gun] + unwrapped, name)
    cleaned = bmesh.new()
    cleaned.from_mesh(gun.data)
    bmesh.ops.triangulate(cleaned, faces=cleaned.faces)
    bmesh.ops.delete(cleaned, geom=[f for f in cleaned.faces if f.calc_area() < 1e-6], context="FACES")
    cleaned.to_mesh(gun.data)
    cleaned.free()
    gun.data.name = name
    describe(gun)
    return gun


def describe(obj):
    obj.data.calc_loop_triangles()
    corners = [Vector(c) for c in obj.bound_box]
    size = ", ".join("%s %.1f..%.1f" % (axis, min(c[i] for c in corners), max(c[i] for c in corners)) for i, axis in enumerate("xyz"))
    print("MODEL: %s has %d triangles, slots %s, %s" % (obj.name, len(obj.data.loop_triangles), [m.name for m in obj.data.materials], size))


def preview(folder, shots):
    """Renders the scene. shots: (name, eye, target, horizontal field of view), in Unreal axes."""
    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.62, 0.7, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.7
    scene.world = world
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 4
    sun.rotation_euler = (0.7, 0.3, 0.6)
    scene.collection.objects.link(sun)
    camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    camera.data.clip_end = 10000
    scene.collection.objects.link(camera)
    scene.camera = camera
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 48
    scene.render.resolution_x, scene.render.resolution_y = 1600, 800
    for name, eye, target, fov in shots:
        e, t = Vector((eye[0], -eye[1], eye[2])), Vector((target[0], -target[1], target[2]))
        camera.location = e
        camera.rotation_euler = (t - e).to_track_quat("-Z", "Y").to_euler()
        camera.data.angle = math.radians(fov)
        scene.render.filepath = os.path.join(folder, f"{name}.png")
        bpy.ops.render.render(write_still=True)
    for obj in (sun, camera):
        bpy.data.objects.remove(obj)


# ---- Export ----

def to_metres(gun):
    """Metres for glTF, which Unreal reads back as centimetres."""
    gun.data.transform(Matrix.Scale(0.01, 4))


def export(obj, folder, name):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.ops.export_scene.gltf(filepath=os.path.join(folder, f"{name}.glb"), use_selection=True, export_format="GLB",
                              export_materials="EXPORT", export_image_format="NONE", export_animations=False)


def separate(gun, number, name):
    """A copy of the gun with only one piece's parts, and only the material slots they use."""
    mesh = gun.data.copy()
    mesh.name = name
    bm = bmesh.new()
    bm.from_mesh(mesh)
    layer = bm.verts.layers.int["piece"]
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if v[layer] != number], context="VERTS")
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    scene.collection.objects.link(obj)
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.material_slot_remove_unused()
    describe(obj)
    return obj
