"""Build the Lost Orbit character rig, editable actions, review scenes, and GLB clips."""

import bpy
import bmesh
from mathutils import Euler, Matrix, Vector
from collections import defaultdict
from math import radians, sqrt
from pathlib import Path
import json
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from LostOrbitAnimationPoses import CLIPS, FPS

ROOT = Path(__file__).resolve().parents[1]
MODELS = ROOT / "SimpleGame" / "Assets" / "Models"
SOURCE = MODELS / "LostOrbit_Companion_v2"
arguments = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUTPUT = Path(arguments[0]).resolve() if arguments else MODELS / "LostOrbit_Animations"
BLEND_FILE = OUTPUT / "LostOrbit_Pioneer_Actions.blend"

SHOULDER = (.252, .0, 1.092)
ELBOW = (.368, .0, .914)
GRIP = (.476, -.018, .695)
HIP = (.132, .0, .619)
KNEE = (.142, -.019, .402)
ANKLE = (.143, .0, .185)
MUZZLE = (0, -.679, .190)
PICK_TIP = (-.250, 0, .542)

BONES = [
    ("Root", None, (0, 0, 0), (0, 0, .28), "Root"),
    ("Pelvis", "Root", (0, 0, .64), (0, 0, .78), "Body"),
    ("Spine", "Pelvis", (0, 0, .77), (0, 0, .96), "Body"),
    ("Chest", "Spine", (0, 0, .95), (0, 0, 1.17), "Body"),
    ("Head", "Chest", (0, 0, 1.18), (0, 0, 1.57), "Body"),
]
for side, sign in (("R", 1), ("L", -1)):
    def signed(point):
        return (sign * point[0], *point[1:])

    BONES.extend([
        (f"UpperArm.{side}", "Chest", signed(SHOULDER), signed(ELBOW), "Arms"),
        (f"Forearm.{side}", f"UpperArm.{side}", signed(ELBOW), signed(GRIP), "Arms"),
        (f"Hand.{side}", f"Forearm.{side}", signed(GRIP), signed((.49, -.065, .655)), "Arms"),
        (f"Thigh.{side}", "Pelvis", signed(HIP), signed(KNEE), "Legs"),
        (f"Shin.{side}", f"Thigh.{side}", signed(KNEE), signed(ANKLE), "Legs"),
        (f"Foot.{side}", f"Shin.{side}", signed(ANKLE), signed((.143, -.18, .092)), "Legs"),
    ])
BONES.extend([
    ("Socket.Rifle", "Hand.R", GRIP, (GRIP[0], GRIP[1] - .17, GRIP[2]), "Equipment"),
    ("Socket.Pickaxe", "Hand.R", GRIP, (GRIP[0], GRIP[1], GRIP[2] + .17), "Equipment"),
    ("Socket.Muzzle", "Socket.Rifle", tuple(Vector(GRIP) + Vector(MUZZLE)),
     tuple(Vector(GRIP) + Vector(MUZZLE) + Vector((0, -.12, 0))), "Equipment"),
    ("Socket.PickTip", "Socket.Pickaxe", tuple(Vector(GRIP) + Vector(PICK_TIP)),
     tuple(Vector(GRIP) + Vector(PICK_TIP) + Vector((-.10, 0, 0))), "Equipment"),
])


def read_catalog(name):
    return json.loads((SOURCE / "Data" / f"{name}.json").read_text(encoding="utf-8-sig"))


def actor_space(right, forward, up=0):
    return Vector((right, -forward, up))


def rotation(pitch=0, roll=0, yaw=0):
    return Euler(tuple(map(radians, (pitch, roll, yaw))), "XYZ").to_quaternion()


def track(keys, frame):
    """Shape-preserving cubic transitions through the authored pose beats."""
    times = list(keys)
    if frame <= times[0]:
        return keys[times[0]]
    if frame >= times[-1]:
        return keys[times[-1]]
    for index, end in enumerate(times[1:], 1):
        if frame <= end:
            break
    start = times[index - 1]
    duration = end - start
    t = (frame - start) / duration

    def evaluate(values):
        if isinstance(values[0], tuple):
            return tuple(evaluate(item) for item in zip(*values))

        def slope(key_index):
            if key_index == 0 or key_index == len(times) - 1:
                return 0.0
            left = times[key_index] - times[key_index - 1]
            right = times[key_index + 1] - times[key_index]
            previous = (values[key_index] - values[key_index - 1]) / left
            following = (values[key_index + 1] - values[key_index]) / right
            if previous * following <= 0:
                return 0.0
            w1, w2 = 2 * right + left, right + 2 * left
            return (w1 + w2) / (w1 / previous + w2 / following)

        return ((2*t**3 - 3*t**2 + 1) * values[index - 1]
                + (t**3 - 2*t**2 + t) * duration * slope(index - 1)
                + (-2*t**3 + 3*t**2) * values[index]
                + (t**3 - t**2) * duration * slope(index))

    return evaluate(list(keys.values()))


def link_collection(scene, name):
    collection = bpy.data.collections.new(name)
    scene.collection.children.link(collection)
    return collection


def move_to(obj, collection):
    collection.objects.link(obj)
    for other in list(obj.users_collection):
        if other != collection:
            other.objects.unlink(obj)


def import_mesh(asset, collection, name=None):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(SOURCE / asset["glb"]), merge_vertices=True)
    created = set(bpy.data.objects) - before
    obj, = [item for item in created if item.type == "MESH"]
    world = obj.matrix_world.copy()
    obj.parent = None
    obj.matrix_world = Matrix.Identity(4)
    obj.data.transform(world)
    for other in created - {obj}:
        bpy.data.objects.remove(other, do_unlink=True)
    obj.name = name or asset["asset_id"]
    move_to(obj, collection)
    obj["source_asset"] = asset["asset_id"]
    for material in obj.data.materials:
        principled = material.node_tree.nodes.get("Principled BSDF")
        if principled:
            material.diffuse_color = principled.inputs["Base Color"].default_value
    return obj


def srgb_to_linear(channel):
    return channel / 12.92 if channel <= .04045 else ((channel + .055) / 1.055) ** 2.4


def recolor(obj, palette, cache):
    for slot in obj.material_slots:
        source = slot.material
        role = source.name.split(".")[0]
        if role not in palette:
            continue
        key = (source, role)
        if key not in cache:
            color = palette[role].lstrip("#")
            color = tuple(srgb_to_linear(int(color[i:i+2], 16) / 255) for i in (0, 2, 4)) + (1,)
            material = source.copy()
            material.name = f"Pioneer | {role}"
            material.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = color
            material.diffuse_color = color
            cache[key] = material
        slot.material = cache[key]


def make_rig(collection):
    armature = bpy.data.armatures.new("Lost Orbit | Pioneer Skeleton")
    rig = bpy.data.objects.new("Pioneer Rig", armature)
    collection.objects.link(rig)
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    bpy.context.view_layer.objects.active = rig
    rig.show_in_front = True
    armature.display_type = "STICK"
    bpy.ops.object.mode_set(mode="EDIT")
    for name, parent, head, tail, _ in BONES:
        bone = armature.edit_bones.new(name)
        bone.head, bone.tail = head, tail
        if parent:
            bone.parent = armature.edit_bones[parent]
    bpy.ops.object.mode_set(mode="OBJECT")
    color = {"Root": "THEME04", "Body": "THEME04", "Arms": "THEME03",
             "Legs": "THEME02", "Equipment": "THEME05"}
    collections = {group: armature.collections.new(group) for group in color}
    for name, _, _, _, group in BONES:
        bone = armature.bones[name]
        bone.color.palette = color[group]
        collections[group].assign(bone)
        rig.pose.bones[name].rotation_mode = "QUATERNION"
    for name in ("Socket.Muzzle", "Socket.PickTip"):
        armature.bones[name].use_deform = False
    rig["forward_blender"] = "-Y"
    rig["appearance_id"] = "LO2_NPC_0000"
    rig["pose_frames_per_second"] = FPS
    return rig


def cut_joint_rings(mesh, heights):
    # Add sections at the elbows/knees to the original low-poly sleeves and pants.
    geometry = bmesh.new()
    geometry.from_mesh(mesh)
    for height in heights:
        bmesh.ops.bisect_plane(
            geometry, geom=[*geometry.verts, *geometry.edges, *geometry.faces], dist=1e-6,
            plane_co=(0, 0, height), plane_no=(0, 0, 1),
        )
    geometry.to_mesh(mesh)
    geometry.free()
    mesh.update()


def component_centers(mesh):
    parent = list(range(len(mesh.vertices)))

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    def union(i, j):
        parent[find(i)] = find(j)

    coords = {}
    for vertex in mesh.vertices:
        key = tuple(round(value, 5) for value in vertex.co)
        union(vertex.index, coords.setdefault(key, vertex.index))
    for edge in mesh.edges:
        union(*edge.vertices)
    components = defaultdict(list)
    for vertex in mesh.vertices:
        components[find(vertex.index)].append(vertex.co)
    centers = {key: sum(values, Vector()) / len(values) for key, values in components.items()}
    return [centers[find(index)] for index in range(len(parent))]


def blend_bones(lower, upper, value, start, end):
    t = max(0, min(1, (value - start) / (end - start)))
    t = t * t * (3 - 2 * t)
    return {bone: weight for bone, weight in ((lower, 1 - t), (upper, t)) if weight > 1e-5}


def assign_weights(kind, vertex, component):
    side = "R" if component.x > 0 else "L"
    if kind in {"head", "face", "hair", "headgear", "species_detail"}:
        return {"Head": 1}
    if kind == "backpack":
        return {"Chest": 1}
    if kind == "accessory":
        return {"Pelvis": 1}
    if kind in {"feet", "gloves"}:
        return {f"{'Foot' if kind == 'feet' else 'Hand'}.{side}": 1}
    if kind == "lower":
        if abs(component.x) > .06:
            return blend_bones(f"Shin.{side}", f"Thigh.{side}", vertex.z, .345, .454)
        return {"Pelvis": 1}
    if kind in {"body", "upper"}:
        if abs(component.x) > .29:
            if kind == "body":
                return {f"Hand.{side}": 1}
            return blend_bones(f"Forearm.{side}", f"UpperArm.{side}", vertex.z, .856, .976)
        if component.z >= 1.115:
            return {"Chest": 1}
        if vertex.z < .82:
            return blend_bones("Pelvis", "Spine", vertex.z, .695, .82)
        return blend_bones("Spine", "Chest", vertex.z, .82, .99)
    raise ValueError(f"Unknown part: {kind}")


def bind_mesh(obj, rig, weights):
    groups = {}
    for index, influences in enumerate(weights):
        for bone, weight in influences.items():
            if bone not in groups:
                groups[bone] = obj.vertex_groups.new(name=bone)
            groups[bone].add([index], weight, "REPLACE")
    obj.parent = rig
    modifier = obj.modifiers.new("Pioneer Skin", "ARMATURE")
    modifier.object = rig


def assemble_character(rig, collection, assets):
    library = read_catalog("npc_part_library")
    profile = read_catalog("npc_appearance_presets")["profiles"][0]
    colors = library["appearance_values"]
    appearance = profile["appearance"]
    palette = dict(zip(("Ivory", "Fabric", "Accent"), colors["outfit_palette"][appearance["outfit_palette"]]))
    palette.update(Skin=colors["skin"][appearance["skin"]], Hair=colors["hair_color"][appearance["hair_color"]])
    mats = {}
    meshes, surfaces = [], []
    for part, index in profile["parts"].items():
        if index < 0:
            continue
        asset_id = library["slots"][part][index]["asset_id"]
        obj = import_mesh(assets[asset_id], collection, f"Pioneer | {part.title()}")
        obj.data.transform(Matrix.Diagonal((library["gender_frame_width_scale"][profile["gender_index"]], 1, 1, 1)))
        recolor(obj, palette, mats)
        if part == "upper":
            cut_joint_rings(obj.data, (.857, .905, .956))
        elif part == "lower":
            cut_joint_rings(obj.data, (.348, .401, .453))
        weights = [assign_weights(part, vertex.co, center)
                   for vertex, center in zip(obj.data.vertices, component_centers(obj.data))]
        bind_mesh(obj, rig, weights)
        meshes.append(obj)
        surfaces.extend((part, vertex.co.copy(), weight)
                        for vertex, weight in zip(obj.data.vertices, weights))
    return meshes, surfaces


def assemble_props(rig, collection, assets):
    props = {}
    for name, asset in (("Rifle", "LO2_EQUIPMENT_011_PulseRifle"),
                        ("Pickaxe", "LO2_EQUIPMENT_016_MiningPick")):
        obj = import_mesh(assets[asset], collection, name)
        socket = f"Socket.{name}"
        obj.data.transform(Matrix.Translation(rig.data.bones[socket].head_local))
        bind_mesh(obj, rig, [{socket: 1}] * len(obj.data.vertices))
        props[name] = obj
    return props


class Pose:
    def __init__(self, rig, surfaces):
        self.rest = {bone.name: bone.matrix_local.copy() for bone in rig.data.bones}
        self.rest_inverse = {name: matrix.inverted() for name, matrix in self.rest.items()}
        self.basis_inverse = {
            name: self.rest_inverse[name] @ (self.rest[parent] if parent else Matrix.Identity(4))
            for name, parent, *_ in BONES
        }
        self.surfaces = surfaces
        self.world = {}
        self.deltas = {}
        self.errors = {}

    def place(self, name, location, attitude, scale=1.0):
        self.world[name] = Matrix.LocRotScale(
            location, attitude @ self.rest[name].to_quaternion(), Vector((scale,) * 3))
        self.deltas[name] = attitude

    def child(self, name, parent, attitude):
        offset = self.rest_inverse[parent] @ self.rest[name].translation
        self.place(name, self.world[parent] @ offset, attitude)

    def limb(self, names, base, target, pole, reference, distal=None):
        upper, lower, extremity = names
        first = self.rest[lower].translation - self.rest[upper].translation
        second = self.rest[extremity].translation - self.rest[lower].translation
        a, b = first.length, second.length
        v = target - base
        direction = v.normalized() if v.length > 1e-6 else Vector((0, 0, -1))
        distance = max(abs(a - b) + .001, min(a + b - .001, v.length))
        axis = pole - direction * direction.dot(pole)
        if axis.length < .0001:
            axis = direction.cross(Vector((.2, 1, .3)))
        along = (a*a - b*b + distance*distance) / (2 * distance)
        joint = base + direction * along + axis.normalized() * sqrt(max(0, a*a - along*along))
        endpoint = base + direction * distance
        upper_attitude = (reference @ first).rotation_difference(joint - base) @ reference
        lower_attitude = (reference @ second).rotation_difference(endpoint - joint) @ reference
        self.place(upper, base, upper_attitude)
        self.place(lower, joint, lower_attitude)
        self.place(extremity, endpoint, distal if distal is not None else lower_attitude)
        self.errors[extremity] = (target - endpoint).length
        return endpoint

    def limb_base(self, bone, parent):
        return self.world[parent] @ (self.rest_inverse[parent] @ self.rest[bone].translation)

    def surface_positions(self):
        skin = {bone: transform @ self.rest_inverse[bone] for bone, transform in self.world.items()}
        for part, vertex, weight in self.surfaces:
            yield part, sum(((skin[bone] @ vertex) * value for bone, value in weight.items()), Vector())

    def frame(self, clip, frame):
        self.errors.clear()
        root = actor_space(*track(clip["root"], frame))
        self.place("Root", root, rotation())
        hip = root + actor_space(*track(clip["hip"], frame))
        pitch, roll, yaw, spine, chest, twist, head, turn = track(clip["core"], frame)
        hips = rotation(pitch, roll, yaw)
        torso = hips @ rotation(spine)
        shoulders = torso @ rotation(chest, 0, twist)
        self.place("Pelvis", hip, hips)
        self.child("Spine", "Pelvis", torso)
        self.child("Chest", "Spine", shoulders)
        self.child("Head", "Chest", shoulders @ rotation(head, 0, turn))

        local = clip.get("local_limbs")
        for side, values in zip(("R", "L"), track(clip["feet"], frame)):
            x, s, z, foot_pitch, foot_yaw = values
            ankle = actor_space(x, s, z)
            attitude = rotation(foot_pitch, 0, foot_yaw)
            if local:
                ankle = hip + hips @ ankle
                attitude = hips @ attitude
            if "settle_feet" in clip:
                settle = track(clip["settle_feet"], frame)
                offset = actor_space(.158, .285, -.286) if side == "R" else actor_space(-.153, .23, -.283)
                ankle = ankle.lerp(hip + offset, settle)
                attitude = attitude.slerp(rotation(yaw=22 if side == "R" else -18), settle)
            thigh = f"Thigh.{side}"
            self.limb((thigh, f"Shin.{side}", f"Foot.{side}"),
                      self.limb_base(thigh, "Pelvis"), ankle,
                      hips @ actor_space(0, 1, .15), hips, attitude)

        tool = clip.get("prop")
        if tool:
            x, s, z, tilt, lean, swivel = track(clip["grip"], frame)
            right = actor_space(x, s, z)
            attitude = rotation(tilt, lean, swivel)
            if tool == "Pickaxe":
                attitude = attitude @ rotation(yaw=90)
            hand_rotation = attitude
        else:
            right, left = (actor_space(*values) for values in track(clip["hands"], frame))
            if local:
                right, left = hip + hips @ right, hip + hips @ left
            hand_rotation = None

        wrist = self.limb(("UpperArm.R", "Forearm.R", "Hand.R"),
                          self.limb_base("UpperArm.R", "Chest"), right,
                          shoulders @ actor_space(1, -.22, -.66), shoulders, hand_rotation)
        if tool:
            left = wrist + attitude @ Vector(clip["support"])
        self.limb(("UpperArm.L", "Forearm.L", "Hand.L"),
                  self.limb_base("UpperArm.L", "Chest"), left,
                  shoulders @ actor_space(-1, -.24, -.62), shoulders, hand_rotation)
        if "wall" in clip:
            hand_contact = track({0: 0, 8: 0, 12: 1, 17: 1, 20: 0, 34: 0}, frame)
            wrist_angle = self.deltas["Hand.R"].slerp(rotation(-100, 0, -3), hand_contact)
            self.place("Hand.R", wrist, wrist_angle)

        for prop, child, offset in (("Rifle", "Muzzle", MUZZLE), ("Pickaxe", "PickTip", PICK_TIP)):
            visible = tool == prop
            prop_rotation = attitude if visible else self.deltas["Hand.R"]
            extent = 1.0 if visible else .0001
            self.place(f"Socket.{prop}", wrist, prop_rotation, extent)
            self.place(f"Socket.{child}", wrist + prop_rotation @ (Vector(offset) * extent),
                       prop_rotation, extent)

        floor = track(clip["floor"], frame) if "floor" in clip else None
        minimum = min(vertex.z for _, vertex in self.surface_positions())
        correction = floor - minimum if floor is not None else max(0, -.015 - minimum)
        if abs(correction) > 1e-6:
            for name, transform in self.world.items():
                if name != "Root":
                    transform.translation.z += correction
        return minimum + correction

    def key(self, rig, frame, previous):
        for name, parent, *_ in BONES:
            bone = rig.pose.bones[name]
            relative = self.world[parent].inverted() @ self.world[name] if parent else self.world[name]
            basis = self.basis_inverse[name] @ relative
            location, quaternion, scale = basis.decompose()
            if name in previous and previous[name].dot(quaternion) < 0:
                quaternion.negate()
            previous[name] = quaternion.copy()
            bone.location = location
            bone.rotation_quaternion = quaternion
            bone.scale = scale
            for path in ("location", "rotation_quaternion", "scale"):
                bone.keyframe_insert(path, frame=frame, group=name)


def make_actions(rig, surfaces):
    data = rig.animation_data_create()
    posing = Pose(rig, surfaces)
    poses = {}
    actions = {}
    for name, clip in CLIPS.items():
        action = bpy.data.actions.new(name)
        slot = action.slots.new(id_type="OBJECT", name="Pioneer")
        data.action, data.action_slot = action, slot
        quaternion_keys = {}
        captured = []
        for frame in range(clip["end"] + 1):
            floor = posing.frame(clip, frame)
            posing.key(rig, frame, quaternion_keys)
            captured.append({"floor": floor, "errors": dict(posing.errors),
                             "bones": {k: v.copy() for k, v in posing.world.items()}})
        action.use_fake_user = True
        action.use_cyclic = clip.get("loop", False)
        action.asset_mark()
        action.asset_data.description = f"{clip['title']} / {clip['end'] / FPS:.2f} s / {FPS} fps"
        action.asset_data.author = "Lost Orbit"
        action["root_motion"] = "Root bone with +Z forward after glTF axis conversion"
        for event, frame in clip["events"].items():
            action.pose_markers.new(event).frame = frame
            action[f"event_{event}"] = frame
        curves = action.layers[0].strips[0].channelbag(slot).fcurves
        for curve in curves:
            for key in curve.keyframe_points:
                key.interpolation = "LINEAR"
        actions[name] = action
        poses[name] = captured
        print(f"{name}: {clip['end'] + 1} frames, {len(curves)} channels",
              "max grip error", [round(max(p["errors"][f"Hand.{side}"] for p in captured), 3)
                                for side in ("R", "L")])
    return actions, poses


def set_action(rig, action):
    data = rig.animation_data_create()
    data.action = action
    data.action_slot = action.slots[0]


def stage_material(name, color, roughness=.78):
    mat = bpy.data.materials.get(name)
    if mat:
        return mat
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    mat.diffuse_color = (*color, 1)
    shader = mat.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = mat.diffuse_color
    shader.inputs["Roughness"].default_value = roughness
    return mat


def stage_box(name, location, size, material, collection):
    bpy.ops.mesh.primitive_cube_add(size=1, location=location)
    obj = bpy.context.object
    obj.name = name
    obj.dimensions = size
    obj.data.materials.append(material)
    move_to(obj, collection)
    return obj


def aim_at(obj, point):
    obj.rotation_euler = (Vector(point) - obj.location).to_track_quat("-Z", "Y").to_euler()


def setup_stage(scene, scenery, travel, perspective):
    try:
        scene.render.engine = "BLENDER_EEVEE_NEXT"
    except TypeError:
        scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 680
    scene.render.resolution_y = 532
    scene.render.resolution_percentage = 100
    scene.view_settings.view_transform = "AgX"
    scene.world = bpy.data.worlds.new(f"{scene.name} | Ambient")
    scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes["Background"]
    bg.inputs["Color"].default_value = (.085, .145, .18, 1)
    bg.inputs["Strength"].default_value = .46
    floor = stage_material("Stage | Slate", (.049, .095, .108))
    rail = stage_material("Stage | Grid", (.091, .17, .177))
    warmth = stage_material("Stage | Marker", (.35, .23, .11))
    mid = -travel * .45
    stage_box("Stage Floor", (0, mid, -.055), (200, 200, .1), floor, scenery)
    for x in (-1.4, 1.4):
        stage_box("Track Edge", (x, mid, .002), (.012, 7, .004), rail, scenery)
    for i in range(-4, 8):
        for x in (-1.36, 1.36):
            stage_box("Range Tick", (x, -.4 * i, .004), (.10, .011, .004), rail, scenery)
    for y in (0, -travel):
        stage_box("Travel Mark", (-.95, y, .004), (.26, .026, .005), warmth, scenery)
    camera_data = bpy.data.cameras.new(f"{scene.name} | Camera")
    cam = bpy.data.objects.new("Review Camera", camera_data)
    scenery.objects.link(cam)
    cam.location = (4.8, mid - (2.45 if perspective == "side" else 4.9), 2.85)
    aim_at(cam, (0, mid, .90))
    camera_data.type = "ORTHO"
    camera_data.ortho_scale = 4.48 if travel > 1 else 3.86 if travel < 0 else 3.2
    scene.camera = cam
    for name, location, power, color, size in (
        ("Key", (2, mid - 3.6, 5.5), 670, (.81, .92, 1.0), 4.0),
        ("Fill", (-3.3, mid - 1.2, 3.1), 310, (.49, .81, 1.0), 3.2),
        ("Rim", (-1.7, mid + 3, 4.2), 670, (1.0, .65, .33), 2.6),
    ):
        data = bpy.data.lights.new(name, "AREA")
        light = bpy.data.objects.new(name, data)
        light.location = location
        aim_at(light, (0, mid, .8))
        data.energy, data.color, data.shape, data.size = power, color, "DISK", size
        scenery.objects.link(light)
    return cam


def preview_effect(collection, name, point, frame, color, scale=.085):
    material = stage_material(name, color)
    shader = material.node_tree.nodes["Principled BSDF"]
    shader.inputs["Emission Color"].default_value = (*color, 1)
    shader.inputs["Emission Strength"].default_value = 5
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=1, location=point)
    flash = bpy.context.object
    flash.name = name
    flash.data.materials.append(material)
    move_to(flash, collection)
    for key, size in ((0, .0001), (frame - 1, .0001), (frame, scale),
                      (frame + 1, scale * .45), (frame + 3, .0001)):
        flash.scale = (size, 1.6 * size, size)
        flash.keyframe_insert("scale", frame=key)


def set_review_view(camera):
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type == "VIEW_3D":
                space = area.spaces.active
                space.overlay.show_overlays = True
                space.shading.color_type = "MATERIAL"
                space.shading.light = "STUDIO"
                space.region_3d.view_rotation = camera.rotation_euler.to_quaternion()
                space.region_3d.view_location = (0, -.4, .95)
                space.region_3d.view_distance = 3.9


def preview_scene(master_rig, meshes, props, name, clip, action, poses, assets):
    scene = bpy.data.scenes.new(f"{list(CLIPS).index(name) + 1:02d} | {name}")
    bpy.context.window.scene = scene
    scene.render.fps = FPS
    scene.frame_start, scene.frame_end = 0, clip["end"]
    scene.use_preview_range = True
    scene.frame_preview_start, scene.frame_preview_end = 0, clip["end"]
    scene["clip_title_ko"] = clip["title"]
    scene["review_scene"] = True
    actor = link_collection(scene, "Animated Pioneer")
    scenery = link_collection(scene, "Review Stage")
    rig = master_rig.copy()
    rig.name = f"Preview | {name}"
    actor.objects.link(rig)
    rig.show_in_front = False
    rig.animation_data_clear()
    set_action(rig, action)
    active_prop = clip.get("prop")
    for original in [*meshes, *([props[active_prop]] if active_prop else [])]:
        obj = original.copy()
        actor.objects.link(obj)
        obj.parent = rig
        obj.modifiers[0].object = rig
    for event, frame in clip["events"].items():
        scene.timeline_markers.new(event, frame=frame)
    travel = clip["root"][max(clip["root"])][1]
    camera = setup_stage(scene, scenery, travel, "side" if travel > 1 else "front")
    if active_prop == "Pickaxe":
        camera.location = (1.75, -6.3, 2.9)
        aim_at(camera, (.07, -.35, .91))
    if "wall" in clip:
        wall = clip["wall"]
        obj = import_mesh(assets["LO2_BUILD_MODULE_005_WallSolid"], scenery, "Low Bulkhead")
        z = max(vertex.co.z for vertex in obj.data.vertices)
        obj.scale.z = wall["height"] / z
        obj.location = (-1, -wall["forward"], 0)
        obj["ledge_height_m"] = wall["height"]
    if active_prop == "Rifle":
        frame = clip["events"]["fire"]
        point = poses[frame]["bones"]["Socket.Muzzle"].translation
        preview_effect(scenery, "Pulse Flash", point, frame, (.18, .88, 1), .105)
    if active_prop == "Pickaxe":
        frame = clip["events"]["ore_impact"]
        point = poses[frame]["bones"]["Socket.PickTip"].translation
        ore = import_mesh(assets["LO2_ENV_VER_005_RockCluster"], scenery, "Ore Node")
        width = max(v.co.x for v in ore.data.vertices) - min(v.co.x for v in ore.data.vertices)
        top = max(v.co.z for v in ore.data.vertices)
        ore.scale = (.58 / width, .52 / width, max(.16, point.z) / top)
        ore.location = (point.x, point.y - .12, 0)
        bpy.context.view_layer.update()
        for i, offset in enumerate(((-.085, .05, -.04), (.033, -.06, -.055), (.15, -.08, -.115))):
            obj = stage_box(f"Ore Crystal {i + 1}", point + Vector(offset),
                            (.092, .082, .094), stage_material("Ore | Copper", (.54, .29, .085), .5),
                            scenery)
            obj.rotation_euler = (.3 + i * .18, .36, .14 + i * .43)
        preview_effect(scenery, "Ore Spark", point, frame, (1, .42, .075), .068)
    scene.frame_set(0)
    return scene, camera


def glb_json(path):
    with path.open("rb") as stream:
        magic, version, length, json_size, chunk_type = struct.unpack("<5I", stream.read(20))
        if (magic, version, length, chunk_type) != (0x46546C67, 2, path.stat().st_size, 0x4E4F534A):
            raise ValueError(f"Invalid GLB: {path}")
        return json.loads(stream.read(json_size))


def export_clips(scene, rig, actions, meshes, props):
    destination = OUTPUT / "GLB"
    destination.mkdir(parents=True, exist_ok=True)
    exported = []
    for name, clip in CLIPS.items():
        set_action(rig, actions[name])
        scene.frame_start, scene.frame_end = 0, clip["end"]
        scene.frame_set(0)
        bpy.ops.object.select_all(action="DESELECT")
        rig.select_set(True)
        for obj in meshes:
            obj.select_set(True)
        if clip.get("prop"):
            props[clip["prop"]].select_set(True)
        bpy.context.view_layer.objects.active = rig
        path = destination / f"{clip['export']}.glb"
        bpy.ops.export_scene.gltf(
            filepath=str(path), use_selection=True, export_format="GLB",
            export_animations=True, export_animation_mode="ACTIVE_ACTIONS",
            export_nla_strips_merged_animation_name=name,
            export_force_sampling=True, export_frame_range=True, export_frame_step=1,
            export_optimize_animation_size=True, export_cameras=False, export_lights=False,
        )
        doc = glb_json(path)
        animation, = doc.get("animations", [])
        assert animation["name"] == name, animation["name"]
        assert doc.get("skins") and len(doc["skins"][0]["joints"]) == len(BONES)
        assert not doc.get("cameras") and not any(
            "Review" in node.get("name", "") for node in doc["nodes"])
        assert all("JOINTS_0" in p["attributes"] and "WEIGHTS_0" in p["attributes"]
                   for mesh in doc["meshes"] for p in mesh["primitives"])
        duration = max(doc["accessors"][sampler["input"]]["max"][0]
                       for sampler in animation["samplers"])
        assert abs(duration - clip["end"] / FPS) < .0001, (name, duration)
        x, forward = clip["root"][max(clip["root"])]
        if clip.get("prop") is None:
            assert any(doc["nodes"][channel["target"]["node"]]["name"] == "Root" and
                       channel["target"]["path"] == "translation"
                       for channel in animation["channels"])
        item = {"action": name, "label_ko": clip["title"], "file": f"GLB/{path.name}",
                "duration_seconds": clip["end"] / FPS, "last_frame": clip["end"],
                "loop": clip.get("loop", False), "root_displacement_gltf_m": [x, 0, forward],
                "event_frames": clip["events"], "prop": clip.get("prop")}
        if "wall" in clip:
            item["review_wall"] = clip["wall"]
        exported.append(item)
        print(f"Verified {path.name}: {len(animation['channels'])} channels, {duration:.3f}s")
    manifest = {"fps": FPS, "gltf_axes": {"up": "+Y", "forward": "+Z"}, "units": "metres",
                "events_are_zero_based": True, "root_bone": "Root",
                "prop_sockets": {"Rifle": "Socket.Rifle", "Muzzle": "Socket.Muzzle",
                                 "Pickaxe": "Socket.Pickaxe", "PickTip": "Socket.PickTip"},
                "clips": exported}
    (OUTPUT / "clips.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n",
                                       encoding="utf-8")


def main():
    if not bpy.app.background:
        raise RuntimeError('Use Blender --background to rebuild the generated animation asset.')
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version = 0
    OUTPUT.mkdir(parents=True, exist_ok=True)
    assets = {asset["asset_id"]: asset for asset in read_catalog("mesh_catalog")["assets"]}
    scene = bpy.context.scene
    scene.name = "00 | Rig and Actions"
    scene.render.fps = FPS
    scene.unit_settings.system = "METRIC"
    collection = link_collection(scene, "Pioneer | Rig, Body and Tools")
    rig = make_rig(collection)
    meshes, surfaces = assemble_character(rig, collection, assets)
    props = assemble_props(rig, collection, assets)
    actions, poses = make_actions(rig, surfaces)
    export_clips(scene, rig, actions, meshes, props)
    preview = None
    for name, clip in CLIPS.items():
        _, cam = preview_scene(rig, meshes, props, name, clip, actions[name], poses[name], assets)
        if preview is None:
            preview = cam
    bpy.context.window.scene = scene
    scene.frame_start, scene.frame_end = 0, CLIPS["Dodge_Roll"]["end"]
    set_action(rig, actions["Dodge_Roll"])
    for event, frame in CLIPS["Dodge_Roll"]["events"].items():
        scene.timeline_markers.new(event, frame=frame)
    scene.frame_set(0)
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    bpy.context.view_layer.objects.active = rig
    set_review_view(preview)
    bpy.ops.wm.save_as_mainfile(filepath=str(BLEND_FILE), compress=True)


if __name__ == "__main__":
    main()
