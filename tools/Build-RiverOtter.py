"""Create the rigged river otter for the RiverWildlife art prototype."""

import math
import sys
from pathlib import Path

import bmesh
sys.path.insert(0, str(Path(__file__).resolve().parent))
from WildlifeCoat import shade_coat

import bpy
from mathutils import Matrix, Quaternion, Vector


ASSET = "Otter"
FPS = 30
ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "Art" / "LowPoly_AgeOfEchoes" / "Prototypes" / "RiverWildlife"
TAU = 2 * math.pi
UP = Vector((0, 0, 1))
CROWN_RISE = 0.061
RIG_BONES = {}
LIMBS = {}


def v(x, y, z):
    return Vector((x, y, z))


def material(name, hex_color, roughness=0.84):
    def linear(channel):
        return channel / 12.92 if channel <= 0.04045 else ((channel + 0.055) / 1.055) ** 2.4

    result = bpy.data.materials.new(f"MAT_{ASSET}_{name}")
    rgb = tuple(linear(int(hex_color[i:i+2], 16)/255) for i in (0, 2, 4))
    result.diffuse_color = (*rgb, 1)
    result.use_nodes = True
    shader = result.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = (*rgb, 1)
    shader.inputs["Roughness"].default_value = roughness
    return result


def mesh_part(name, vertices, faces, colors, weights):
    name = f"SKM_MOB_{ASSET}_{name}"
    data = bpy.data.meshes.new(name)
    data.from_pydata(vertices, [], faces)
    data.update()
    part = bpy.data.objects.new(name, data)
    COLLECTION.objects.link(part)
    for color in dict.fromkeys(colors):
        data.materials.append(MATERIALS[color])
    for polygon, color in zip(data.polygons, colors):
        polygon.material_index = data.materials.find(MATERIALS[color].name)
        polygon.use_smooth = True

    editable = bmesh.new()
    editable.from_mesh(data)
    bmesh.ops.recalc_face_normals(editable, faces=list(editable.faces))
    editable.to_mesh(data)
    editable.free()

    groups = {}
    for index, assignment in enumerate(weights):
        for bone, weight in assignment.items():
            if weight <= 0:
                continue
            if bone not in groups:
                groups[bone] = part.vertex_groups.new(name=bone)
            groups[bone].add([index], weight, "REPLACE")
    if name.endswith(("_Body", "_Tail")) or "_Leg_" in name:
        bpy.context.view_layer.objects.active = part
        contour = part.modifiers.new("Streamlined coat silhouette", "SUBSURF")
        contour.levels = 1
        bpy.ops.object.modifier_apply(modifier=contour.name)
        reduce = part.modifiers.new("Preserve outline", "DECIMATE")
        reduce.ratio = .57
        bpy.ops.object.modifier_apply(modifier=reduce.name)
    part.parent = ARMATURE
    modifier = part.modifiers.new("Skeletal Deformation", "ARMATURE")
    modifier.object = ARMATURE
    return part


def tube_faces(rings, sides):
    faces = [tuple(reversed(range(sides)))]
    for ring in range(rings - 1):
        for i in range(sides):
            a = ring * sides + i
            b = ring * sides + (i + 1) % sides
            c, d = b + sides, a + sides
            if (i + ring) % 2 == 0:
                faces.extend(((a, b, c), (a, c, d)))
            else:
                faces.extend(((a, b, d), (b, c, d)))
    faces.append(tuple(range((rings - 1) * sides, rings * sides)))
    return faces


def y_tube(name, rings, sides, color_fn, relief, centerline=None):
    vertices, weights = [], []
    for ring, (y, center_z, rx, rz, assignment) in enumerate(rings):
        head_relief = 0.65 if name == "Body" and y < -0.445 else 1.0
        center_x = 0.0 if centerline is None else centerline[ring]
        for i in range(sides):
            theta = i * TAU / sides
            theta += head_relief*(0.19*math.sin(2*theta)+0.11*math.sin(3*theta))*math.sin(ring*1.69)
            vary = math.sin(ring*1.91)*math.cos(3*theta)
            depth = 0.0 if ring in (0, len(rings)-1) else relief*head_relief*vary
            fullness = 1 + 0.035*head_relief*math.cos(5*theta)*math.sin(ring*2.31)
            vertices.append((center_x+rx*fullness*math.sin(theta), y+depth, center_z+rz*fullness*math.cos(theta)))
            weights.append(assignment)
    faces = tube_faces(len(rings), sides)
    colors = [color_fn(0, sides/2)]
    for face in faces[1:-1]:
        rings_on_face = [vert//sides for vert in face]
        # The angular midpoint must wrap at the seam on the top of the animal.
        side_indices = [vert%sides for vert in face]
        if max(side_indices)-min(side_indices) > 1:
            side_indices = [sides if angle == 0 else angle for angle in side_indices]
        colors.append(color_fn(sum(rings_on_face)/3, sum(side_indices)/3))
    colors.append(color_fn(len(rings)-1, sides/2))
    return mesh_part(name, vertices, faces, colors, weights)


def egg_geometry(center, scale, sides, rows, rotation=None):
    cx, cy, cz = center
    sx, sy, sz = scale
    transform = rotation or Matrix.Identity(3)
    vertices = [tuple(v(cx, cy, cz) + transform @ v(0, 0, sz))]
    for row in range(1, rows):
        phi = math.pi * row / rows
        for i in range(sides):
            theta = TAU * (i + (row % 2) * 0.22) / sides
            point = v(sx * math.sin(phi) * math.cos(theta),
                      sy * math.sin(phi) * math.sin(theta), sz * math.cos(phi))
            vertices.append(tuple(v(cx, cy, cz) + transform @ point))
    bottom = len(vertices)
    vertices.append(tuple(v(cx, cy, cz) + transform @ v(0, 0, -sz)))
    faces = []
    for i in range(sides):
        nxt = (i + 1) % sides
        faces.append((0, 1+i, 1+nxt))
        for row in range(rows-2):
            a, b = 1+row*sides+i, 1+row*sides+nxt
            faces.extend(((a, a+sides, b+sides), (a, b+sides, b)))
        faces.append((bottom, bottom-sides+nxt, bottom-sides+i))
    return vertices, faces


def egg(name, center, scale, bone, color, sides=9, rows=4, rotation=None):
    vertices, faces = egg_geometry(center, scale, sides, rows, rotation)
    return mesh_part(name, vertices, faces, [color] * len(faces), [{bone: 1}] * len(vertices))


def joint(hip, foot, upper, lower, forward_bend):
    reach = foot - hip
    distance = reach.length
    if not abs(upper - lower) < distance < upper + lower:
        raise ValueError(f"Out of reach: {distance:.4f}, links {upper:.4f}, {lower:.4f}")
    axis = reach / distance
    projected = forward_bend - axis * forward_bend.dot(axis)
    projected.normalize()
    d = (upper**2 - lower**2 + distance**2) / (2 * distance)
    h = math.sqrt(upper**2 - d**2)
    return hip + axis * d + projected * h


def paw(label, offset, fore):
    cx, cy, cz = offset
    radius = 0.071 if fore else 0.066
    # The sculpted front edge and its two recesses describe three broad toes.
    outline = ((-0.71, 0.036), (0.71, 0.036), (1, 0.005), (0.98, -0.038),
               (0.86, -0.059), (0.59, -0.063), (0.38, -0.051), (0.23, -0.065),
               (-0.23, -0.065), (-0.38, -0.051), (-0.59, -0.063), (-0.86, -0.059),
               (-0.98, -0.038), (-1, 0.005))
    verts = []
    for z, factor, advance in ((0.001, 0.91, 0), (0.019, 1, 0), (0.039, 0.78, 0.005),
                               (cz + 0.013, 0.55, 0.010)):
        verts.extend((cx + x * radius * factor, cy + y * (1 if factor >= 0.91 else 0.69) + advance, z)
                     for x, y in outline)
    faces = tube_faces(4, len(outline))
    mesh_part(f"Paw_{label}", verts, faces, ["Paw"] * len(faces), [{f"Paw_{label}": 1}] * len(verts))

    nails, nail_faces = [], []
    for lateral in (-0.69, 0, 0.69):
        points, indices = egg_geometry((cx+radius*lateral, cy-0.060, 0.015),
                                       (0.0115, 0.008, 0.006), sides=6, rows=3)
        nail_faces.extend(tuple(len(nails) + index for index in face) for face in indices)
        nails.extend(points)
    mesh_part(f"Claws_{label}", nails, nail_faces, ["Claw"] * len(nail_faces),
              [{f"Paw_{label}": 1}] * len(nails))


def leg(label, hip, knee, foot, fore):
    upper_name, lower_name = f"Upper_{label}", f"Lower_{label}"
    limb = (hip, hip.lerp(knee, 0.48), hip.lerp(knee, 0.90),
            knee.lerp(foot, 0.18), knee.lerp(foot, 0.62), foot)
    if fore:
        radii = ((0.065, 0.066), (0.056, 0.055), (0.046, 0.046),
                 (0.042, 0.042), (0.035, 0.035), (0.034, 0.035))
    else:
        radii = ((0.083, 0.106), (0.073, 0.083), (0.052, 0.058),
                 (0.046, 0.042), (0.037, 0.037), (0.035, 0.035))
    weights = ({upper_name: 1}, {upper_name: 1}, {upper_name: 0.65, lower_name: 0.35},
               {upper_name: 0.25, lower_name: 0.75}, {lower_name: 1}, {lower_name: 1})
    sides = 8
    vertices = []
    for ring, (point, (rx, ry)) in enumerate(zip(limb, radii)):
        rx *= 1.25
        ry *= 1.19
        # Bury the upper ring in the trunk so the shoulder and haunch read as one form.
        inset = math.copysign(0.035 if fore else 0.027, point.x) if ring == 0 else 0
        for i in range(sides):
            angle = (i + (ring%2)*0.28) * TAU / sides
            vertices.append((point.x-inset+rx*math.sin(angle), point.y+ry*math.cos(angle), point.z))
    faces = tube_faces(len(limb), sides)
    colors = ["Flank"] + ["Flank"] * (2 * sides * 2) + ["Leg"] * (2 * sides * 3) + ["Leg"]
    mesh_part(f"Leg_{label}", vertices, faces, colors, [w for w in weights for _ in range(sides)])
    paw(label, foot, fore)


def add_rig():
    def bone(name, head, tail, parent=None):
        data = ARMATURE.data.edit_bones.new(name)
        data.head, data.tail = head, tail
        if parent:
            data.parent = ARMATURE.data.edit_bones[parent]
        RIG_BONES[name] = (Vector(head), Vector(tail), parent)

    bpy.context.view_layer.objects.active = ARMATURE
    ARMATURE.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bone("Root", (0, 0, 0), (0, 0, 0.12))
    bone("Pelvis", (0, 0.285, 0.278), (0, 0.03, 0.272), "Root")
    bone("Spine", (0, 0.03, 0.272), (0, -0.165, 0.276), "Pelvis")
    bone("Chest", (0, -0.165, 0.276), (0, -0.325, 0.300), "Spine")
    bone("Neck", (0, -0.325, 0.300), (0, -0.458, 0.418+CROWN_RISE), "Chest")
    bone("Head", (0, -0.458, 0.418+CROWN_RISE), (0, -0.635, 0.434+CROWN_RISE), "Neck")
    bone("TailBase", (0, 0.387, 0.236), (0.056, 0.563, 0.103), "Pelvis")
    bone("TailMid", (0.056, 0.563, 0.103), (0.124, 0.793, 0.043), "TailBase")
    bone("TailTip", (0.124, 0.793, 0.043), (0.181, 1.027, 0.027), "TailMid")
    for side, sign in (("L", 1), ("R", -1)):
        for tag, fore in (("Fore", True), ("Hind", False)):
            label = f"{tag}_{side}"
            hip = v(sign * (0.146 if fore else 0.138), -0.304 if fore else 0.268, 0.241 if fore else 0.266)
            foot = v(sign * (0.174 if fore else 0.152), -0.346 if fore else 0.292, 0.048)
            upper, lower = (0.113, 0.117) if fore else (0.124, 0.120)
            bend = v(0, 1 if fore else -1, 0)
            anchor = "Chest" if fore else "Pelvis"
            knee = joint(hip, foot, upper, lower, bend)
            bone(f"Upper_{label}", hip, knee, anchor)
            bone(f"Lower_{label}", knee, foot, f"Upper_{label}")
            bone(f"Paw_{label}", foot, foot + v(0, -0.056, -0.006), f"Lower_{label}")
            LIMBS[label] = (hip, knee, foot, upper, lower, bend, anchor)
    bpy.ops.object.mode_set(mode="OBJECT")


def build_meshes():
    bib_widths = (4.60, 3.80, 3.60, 3.65, 3.90, 4.42, 4.66, 4.18, 2.70, 1.72, 1.15, 0.84, 0.42, 0, 0, 0)

    def fur(ring, segment):
        start = min(int(ring), len(bib_widths)-2)
        bib = bib_widths[start] + (ring-start)*(bib_widths[start+1]-bib_widths[start])
        from_bottom = abs(segment-7)
        if from_bottom < bib:
            return "Bib"
        if bib > 0.4 and from_bottom < bib+0.42:
            return "NeckTan"
        if from_bottom < 2.7 + 0.55*math.cos(ring*0.83):
            return "Flank"
        return "Back"

    body = [
        (-0.650, 0.432+CROWN_RISE, 0.078, 0.051, {"Head": 1}),
        (-0.610, 0.435+CROWN_RISE, 0.132, 0.082, {"Head": 1}),
        (-0.558, 0.447+CROWN_RISE, 0.155, 0.126, {"Head": 1}),
        (-0.509, 0.447+CROWN_RISE, 0.170, 0.136, {"Head": 1}),
        (-0.459, 0.431+CROWN_RISE, 0.159, 0.130, {"Head": 0.87, "Neck": 0.13}),
        (-0.402, 0.428, 0.157, 0.147, {"Head": 0.38, "Neck": 0.62}),
        (-0.346, 0.351, 0.163, 0.163, {"Neck": 0.81, "Chest": 0.19}),
        (-0.279, 0.289, 0.181, 0.184, {"Neck": 0.37, "Chest": 0.63}),
        (-0.193, 0.274, 0.193, 0.181, {"Chest": 0.84, "Spine": 0.16}),
        (-0.090, 0.284, 0.194, 0.166, {"Chest": 0.36, "Spine": 0.64}),
        (0.021, 0.302, 0.205, 0.172, {"Spine": 0.81, "Pelvis": 0.19}),
        (0.136, 0.314, 0.208, 0.186, {"Spine": 0.39, "Pelvis": 0.61}),
        (0.240, 0.315, 0.207, 0.184, {"Spine": 0.16, "Pelvis": 0.84}),
        (0.335, 0.289, 0.187, 0.167, {"Pelvis": 0.94, "TailBase": 0.06}),
        (0.414, 0.245, 0.147, 0.139, {"Pelvis": 0.69, "TailBase": 0.31}),
        (0.474, 0.189, 0.099, 0.090, {"Pelvis": 0.31, "TailBase": 0.69}),
    ]
    y_tube("Body", body, 14, fur, relief=0.005)
    tail = [
        (0.381, 0.251, 0.135, 0.120, {"Pelvis": 0.78, "TailBase": 0.22}),
        (0.452, 0.182, 0.119, 0.088, {"Pelvis": 0.44, "TailBase": 0.56}),
        (0.531, 0.118, 0.112, 0.062, {"Pelvis": 0.10, "TailBase": 0.77, "TailMid": 0.13}),
        (0.621, 0.077, 0.103, 0.044, {"TailBase": 0.40, "TailMid": 0.60}),
        (0.716, 0.057, 0.090, 0.035, {"TailBase": 0.08, "TailMid": 0.78, "TailTip": 0.14}),
        (0.814, 0.045, 0.075, 0.027, {"TailMid": 0.45, "TailTip": 0.55}),
        (0.905, 0.039, 0.059, 0.023, {"TailTip": 1}),
        (0.976, 0.034, 0.036, 0.018, {"TailTip": 1}),
        (1.027, 0.029, 0.012, 0.010, {"TailTip": 1}),
    ]
    tail = [(0.381 + (y - 0.381) * .95, z, w * 1.12, h, weights) for y, z, w, h, weights in tail]
    y_tube("Tail", tail, 10, lambda ring, segment: "Flank" if 3.3 < segment < 6.7 else "Back",
           relief=0.011, centerline=(0.003, 0.015, 0.035, 0.065, 0.093, 0.102, 0.119, 0.128, 0.136))

    for label, (hip, knee, foot, _, _, _, _) in LIMBS.items():
        leg(label, hip, knee, foot, label.startswith("Fore"))

    def head_part(name, x, y, z, scale, color, **options):
        egg(name, (x, y, z+CROWN_RISE), scale, "Head", color, **options)

    for tag, side in (("L", 1), ("R", -1)):
        ear_tilt = Matrix.Rotation(side*0.34, 3, "Y") @ Matrix.Rotation(side*0.16, 3, "Z")
        head_part(f"Ear_{tag}", side*0.144, -0.461, 0.510, (0.039, 0.025, 0.039),
                  "EarRim", rotation=ear_tilt)
        head_part(f"EarInner_{tag}", side*0.149, -0.481, 0.513, (0.026, 0.009, 0.026),
                  "Ear", sides=8, rows=3, rotation=ear_tilt)

        eye_tilt = Matrix.Rotation(side*0.61, 3, "Z")
        head_part(f"EyeRim_{tag}", side*0.137, -0.573, 0.473, (0.018, 0.026, 0.021),
                  "Brow", rotation=eye_tilt)
        head_part(f"Eye_{tag}", side*0.148, -0.580, 0.475, (0.014, 0.018, 0.016),
                  "Eye", rotation=eye_tilt)
        head_part(f"EyeGlint_{tag}", side*0.156, -0.590, 0.483, (0.0043, 0.0047, 0.0043),
                  "Glint", sides=6, rows=3)

        head_part(f"WhiskerPad_{tag}", side*0.049, -0.654, 0.429, (0.067, 0.047, 0.035), "Bib")

    head_part("Jaw", 0, -0.623, 0.402, (0.106, 0.080, 0.029), "NeckTan")
    head_part("Nose", 0, -0.687, 0.455, (0.051, 0.029, 0.026), "Nose", sides=8)
    build_whiskers()


def build_whiskers():
    points, faces = [], []
    for sign in (-1, 1):
        for index in range(3):
            root = v(sign*(0.080+index*0.008), -0.690+index*0.011, 0.433+CROWN_RISE-index*0.011)
            end = v(sign*(0.136+index*0.011), -0.705+index*0.013, root.z-0.006-index*0.003)
            midpoint = root.lerp(end, 0.48)+v(0, 0, 0.003)
            direction = (end-root).normalized()
            across = direction.cross(UP).normalized()
            offset = len(points)
            for center, radius in ((root, 0.0020), (midpoint, 0.0016), (end, 0.0004)):
                for step in range(3):
                    angle = step*TAU/3
                    points.append(center+radius*(UP*math.cos(angle)+across*math.sin(angle)))
            faces.extend(tuple(offset+i for i in face) for face in tube_faces(3, 3))
    mesh_part("Whiskers", points, faces, ["Whisker"]*len(faces), [{"Head": 1}]*len(points))


def ease(t):
    t = max(0, min(1, t))
    return t*t*(3-2*t)


def envelope(t, keys):
    for (start, a), (end, b) in zip(keys, keys[1:]):
        if t <= end:
            return a + (b-a) * ease((t-start)/(end-start))
    return keys[-1][1]


def rotation(rx=0, ry=0, rz=0):
    return Quaternion(UP, rz) @ Quaternion(v(0, 1, 0), ry) @ Quaternion(v(1, 0, 0), rx)


def gait(t, label, running):
    if running:
        offsets = {"Fore_L": 0.13, "Fore_R": 0.05, "Hind_L": 0.57, "Hind_R": 0.50}
        duty, travel = 0.30, 0.147
        lift = 0.080 if label.startswith("Fore") else 0.063
    else:
        offsets = {"Fore_L": 0.26, "Fore_R": 0.76, "Hind_L": 0.0, "Hind_R": 0.50}
        duty, travel = 0.67, 0.154
        lift = 0.038 if label.startswith("Fore") else 0.029
    phase = (t-offsets[label]) % 1
    if phase < duty:
        return travel*(phase/duty-0.5), 0, 0
    step = (phase-duty)/(1-duty)
    height = lift*math.sin(math.pi*step)**1.28
    toe_angle = 0.24*math.sin(TAU*step)
    toe_angle = math.copysign(min(abs(toe_angle), height*10.5), toe_angle)
    return travel*(0.5-ease(step)), height, toe_angle


def pose_motion(clip, t):
    root = v(0, 0, 0)
    angle = 0.0
    rise, pitch, roll, bend, look, tail_shift, tail_lift = 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0
    phase = TAU*t
    if clip == "Idle":
        rise = (1-math.cos(phase))*0.003
        bend = 0.025 * math.sin(phase)
        look = 0.046 * math.sin(phase)
        tail_shift = 0.10 * math.sin(phase)
        tail_lift = 0.015 * math.sin(phase)
    elif clip == "Walk":
        rise = 0.006 * math.sin(phase*2)
        pitch = 0.024 * math.cos(phase*2)
        roll = 0.028 * math.cos(phase)
        look = -0.021 * math.cos(phase)
        tail_shift = 0.12 * math.sin(phase-0.3)
        tail_lift = 0.012 * math.sin(phase*2)
    elif clip == "Run":
        rise = 0.005 + 0.010 * math.cos(phase+0.10)
        pitch = 0.047 * math.sin(phase-0.54)
        roll = 0.027 * math.cos(phase)
        bend = 0.055 * math.cos(phase+0.25)
        look = 0.025 * math.sin(phase)
        tail_shift = 0.07 * math.sin(phase-0.60)
        tail_lift = 0.072 + 0.096 * math.sin(phase-0.75)
    elif clip == "Jump":
        height = max(0.0, min(1.0, (t-0.28)/0.45))
        root.z = 0.282 * 4 * height * (1-height)
        rise = envelope(t, ((0, 0), (0.17, -0.043), (0.29, 0.007), (0.73, 0.001), (0.83, -0.034), (1, 0)))
        pitch = envelope(t, ((0, 0), (0.17, 0.044), (0.36, -0.058), (0.58, -0.013), (0.73, 0.061), (0.88, -0.015), (1, 0)))
        bend = 0.09 * math.sin(math.pi * height)
        tail_lift = 0.2 * math.sin(math.pi * height) + max(0, -rise)*1.15
    else:
        direction = 1 if clip == "Turn_L45" else -1
        angle = direction * math.pi/4 * ease(t)
        rise = -0.018*math.sin(math.pi*t)
        roll = direction * 0.022*math.sin(phase)
        look = direction * 0.13*math.sin(math.pi*t)
        tail_shift = -direction * 0.22*math.sin(math.pi*t)

    yaw = rotation(rz=angle)
    pelvis_rotation = rotation(rx=pitch, ry=roll, rz=angle)
    posed = {"Root": (root, yaw)}

    def relative(name, rx=0, ry=0, rz=0):
        head, _, parent = RIG_BONES[name]
        parent_head, parent_rot = posed[parent]
        offset = head - RIG_BONES[parent][0]
        posed[name] = (parent_head + parent_rot @ offset, parent_rot @ rotation(rx, ry, rz))

    hip_center = RIG_BONES["Pelvis"][0]
    posed["Pelvis"] = (root + yaw @ hip_center + v(0, 0, rise), pelvis_rotation)
    relative("Spine", bend)
    relative("Chest", -0.38*pitch, -0.46*roll)
    relative("Neck", 0.7*bend-0.24*pitch, rz=0.43*look)
    relative("Head", -0.45*bend-0.14*pitch, -0.20*roll, 0.57*look)
    relative("TailBase", tail_lift-0.78*pitch, rz=tail_shift)
    relative("TailMid", 0.45*tail_lift, rz=0.68*tail_shift)
    relative("TailTip", 0.29*tail_lift, rz=0.45*tail_shift)

    for label, (hip, _, foot, upper, lower, bend_axis, anchor) in LIMBS.items():
        anchor_position, anchor_rotation = posed[anchor]
        new_hip = anchor_position + anchor_rotation @ (hip - RIG_BONES[anchor][0])
        target = foot.copy()
        toe_pitch = 0.0
        if clip in ("Walk", "Run"):
            travel, lift, toe_pitch = gait(t, label, clip == "Run")
            center = 0.050 if label.startswith("Fore") else -0.011
            target += v(0, travel + center, lift + (0.0013 if clip == "Run" else 0))
        elif clip == "Jump":
            fold = envelope(t, ((0, 0), (0.24, 0), (0.40, 1), (0.55, 0.84), (0.72, 0), (1, 0)))
            fore = label.startswith("Fore")
            target += v(0, (-0.039 if fore else 0.029)*fold, root.z + (0.061 if fore else 0.044)*fold)
            toe_pitch = 0.28 * fold
        elif clip.startswith("Turn"):
            # Two short placements keep every paw within reach of the low stance.
            schedules = {"Fore_L": (0.01, 0.44), "Hind_R": (0.13, 0.54),
                         "Fore_R": (0.41, 0.80), "Hind_L": (0.54, 0.98)}
            order = label if direction > 0 else label[:-1] + ("R" if label.endswith("L") else "L")
            start, end = schedules[order]
            half = int(t >= 0.5)
            swing = max(0, min(1, (t*2-half-start)/(end-start)))
            step_turn = rotation(rz=direction * math.pi/8 * (half+ease(swing)))
            target = step_turn @ target + v(0, 0, 0.028 * math.sin(math.pi*swing)**1.4)

        try:
            new_knee = joint(new_hip, target, upper, lower, yaw @ bend_axis)
        except ValueError as error:
            raise ValueError(f"{label}: {error}") from error
        for name, start, end in ((f"Upper_{label}", new_hip, new_knee), (f"Lower_{label}", new_knee, target)):
            original_head, original_tail, _ = RIG_BONES[name]
            reference = yaw @ (original_tail - original_head)
            posed[name] = (start, reference.rotation_difference(end-start) @ yaw)
        foot_yaw = step_turn if clip.startswith("Turn") else yaw
        posed[f"Paw_{label}"] = (target, foot_yaw @ rotation(rx=toe_pitch))
    return posed


def animate(name, intervals, loop, speed=None):
    action = bpy.data.actions.new(name)
    action.use_fake_user = True
    action["loop"] = loop
    if speed is not None:
        action["nominal_speed_mps"] = speed
    ARMATURE.animation_data_create().action = action
    last_rotations = {}
    for sample in range(intervals + 1):
        phase = 0 if loop and sample == intervals else sample / intervals
        try:
            targets = pose_motion(name, phase)
        except ValueError as error:
            raise ValueError(f"{name}, sample {sample}/{intervals}: {error}") from error
        world = {}
        for bone_name, (start, q) in targets.items():
            pose = ARMATURE.pose.bones[bone_name]
            rest = pose.bone.matrix_local
            matrix = (q @ rest.to_quaternion()).to_matrix().to_4x4()
            matrix.translation = start
            world[bone_name] = matrix
            options = {}
            if pose.parent:
                options = {"parent_matrix": world[pose.parent.name],
                           "parent_matrix_local": pose.parent.bone.matrix_local}
            local = pose.bone.convert_local_to_pose(matrix, rest, invert=True, **options)
            local_rotation = local.to_quaternion()
            if bone_name in last_rotations and local_rotation.dot(last_rotations[bone_name]) < 0:
                local_rotation.negate()
            last_rotations[bone_name] = local_rotation
            pose.location = local.translation
            pose.rotation_mode = "QUATERNION"
            pose.rotation_quaternion = local_rotation
            pose.keyframe_insert(data_path="location", frame=sample+1, group=bone_name)
            pose.keyframe_insert(data_path="rotation_quaternion", frame=sample+1, group=bone_name)
    for layer in action.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for channel in bag.fcurves:
                    for point in channel.keyframe_points:
                        point.interpolation = "LINEAR"
    ARMATURE.animation_data.action = None


def setup():
    global ARMATURE, COLLECTION, MATERIALS
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.render.fps = FPS
    scene.frame_start, scene.frame_end = 1, 65
    COLLECTION = bpy.data.collections.new(f"MOB_{ASSET}")
    scene.collection.children.link(COLLECTION)
    ARMATURE = bpy.data.objects.new(f"RIG_MOB_{ASSET}", bpy.data.armatures.new(f"RIG_MOB_{ASSET}"))
    COLLECTION.objects.link(ARMATURE)
    MATERIALS = {
        "Back": material("Brown", "5F493C"),
        "Flank": material("Flank", "6C5443"),
        "NeckTan": material("LightBrown", "A68D72"),
        "Bib": material("ThroatCream", "C1AA89"),
        "Leg": material("Leg", "563B30"),
        "Paw": material("Paw", "514038"),
        "Claw": material("Claw", "746053"),
        "Ear": material("EarWarm", "5C3C31"),
        "EarRim": material("EarRim", "8F634D"),
        "Brow": material("Brow", "694532"),
        "Eye": material("Eye", "241B16", 0.35),
        "Glint": material("EyeGlint", "DCC999", 0.40),
        "Nose": material("Nose", "4D3831", 0.58),
        "Whisker": material("Whisker", "D4B99A"),
    }


def main(output):
    setup()
    add_rig()
    build_meshes()
    coat = [material("Coat%02d" % i, rgb) for i, rgb in enumerate((
        "4A392F", "574236", "624B3E", "705746", "806651", "937860", "A58D73", "C1AA89"))]
    for obj in COLLECTION.objects:
        if obj.type == "MESH" and (obj.name.endswith(("_Body", "_Tail")) or "_Leg_" in obj.name):
            shade_coat(obj, coat, .016)
    for name, intervals, loop, speed in (
        ("Idle", 64, True, None), ("Walk", 28, True, 0.246), ("Run", 18, True, 0.817),
        ("Jump", 32, False, None), ("Turn_L45", 24, False, None), ("Turn_R45", 24, False, None),
    ):
        animate(name, intervals, loop, speed)
    ARMATURE.animation_data.action = bpy.data.actions["Idle"]
    bpy.context.scene.frame_set(1)
    ARMATURE.select_set(False)
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type == "VIEW_3D":
                viewport = area.spaces.active.region_3d
                viewport.view_rotation = v(-3.0, 3.6, -2.3).to_track_quat("-Z", "Y")
                viewport.view_location = v(0, 0.15, 0.27)
                viewport.view_distance = 2.35
    output.mkdir(parents=True, exist_ok=True)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.context.preferences.filepaths.file_preview_type = "NONE"
    bpy.ops.wm.save_as_mainfile(filepath=str(output / "RiverOtter.blend"))
    bpy.ops.export_scene.gltf(
        filepath=str(output / "MOB_Otter_Rigged.glb"), export_format="GLB",
        export_animation_mode="ACTIONS", export_frame_range=False,
        export_anim_slide_to_zero=True,
        export_force_sampling=True, export_animations=True, export_all_influences=False,
        export_yup=True, export_extras=True,
    )


if __name__ == "__main__":
    arguments = sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else []
    main(Path(arguments[0]).resolve() if arguments else OUTPUT)
