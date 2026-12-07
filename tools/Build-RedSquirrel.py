"""Build the editable red squirrel and export its skinned game asset in Blender.

Run with Blender in background mode: blender -b -t 4 -P tools/Build-RedSquirrel.py
"""

import math
from pathlib import Path

import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from WildlifeCoat import shade_coat

import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree


FPS = 30
OUT = Path(__file__).resolve().parents[1] / "Art/LowPoly_AgeOfEchoes/Prototypes/RiverWildlife"
PART = "SKM_MOB_RedSquirrel_"
TAU = 2 * math.pi


def point(side, forward, height):
    """Blender -Y is forward, which exports as glTF +Z."""
    return Vector((side, -forward, height))


def forward(position):
    return -position.y


def color_channel(value):
    value /= 255
    return value / 12.92 if value <= 0.04045 else ((value + .055) / 1.055) ** 2.4


def material(name, rgb):
    values = tuple(color_channel(c) for c in rgb) + (1,)
    mat = bpy.data.materials.new("MAT_RedSquirrel_" + name)
    mat.diffuse_color = values
    mat.use_nodes = True
    shader = mat.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = values
    shader.inputs["Roughness"].default_value = .83
    return mat


class Squirrel:
    def __init__(self):
        self.collection = bpy.data.collections.new("MOB_RedSquirrel")
        bpy.context.scene.collection.children.link(self.collection)
        self.palette = [
            material("Russet", (146, 78, 49)),
            material("Copper", (165, 93, 53)),
            material("DarkRusset", (112, 64, 43)),
            material("Ivory", (214, 188, 151)),
            material("Apricot", (151, 94, 68)),
            material("Coffee", (92, 55, 41)),
            material("Eye", (38, 24, 19)),
            material("EyeCatchlight", (251, 224, 173)),
            material("EyeRim", (124, 82, 52)),
        ]
        self.spine_head = point(0, -.104, .223)
        self.shoulder = point(0, .097, .253)
        self.head = point(0, .145, .298)
        self.tail_points = [
            point(0, -.172, .237), point(0, -.239, .288), point(0, -.285, .368),
            point(0, -.295, .455), point(0, -.312, .530), point(0, -.363, .595),
            point(0, -.462, .584), point(.008, -.537, .494),
        ]
        self.ears = {}
        self.limbs = {}
        self.bones = {}
        self.define_skeleton()
        self.create_rig()
        self.create_meshes()

    def add_bone(self, name, start, end, parent=None):
        self.bones[name] = (start, end, parent)

    def define_skeleton(self):
        self.add_bone("Root", point(0, 0, 0), point(0, 0, .10))
        self.add_bone("Pelvis", self.spine_head, self.spine_head + point(0, .055, 0), "Root")
        self.add_bone("Spine", self.spine_head, self.shoulder, "Pelvis")
        self.add_bone("Head", self.head, self.head + point(0, .086, .013), "Spine")
        for side, sign in (("L", 1), ("R", -1)):
            ear_base = self.head + point(sign * .053, -.018, .067)
            ear_tip = ear_base + point(sign * .029, -.042, .145)
            ear_name = "Ear." + side
            self.ears[ear_name] = (ear_base, ear_tip)
            self.add_bone(ear_name, ear_base, ear_tip, "Head")
            self.define_limb("Fore." + side, sign, True)
            self.define_limb("Hind." + side, sign, False)
        parent = "Pelvis"
        for index, (head, tip) in enumerate(zip(self.tail_points, self.tail_points[1:]), 1):
            name = f"Tail.{index:02}"
            self.add_bone(name, head, tip, parent)
            parent = name

    def define_limb(self, name, sign, fore):
        if fore:
            hip = point(sign * .067, .113, .178)
            knee = point(sign * .073, .073, .101)
            ankle = point(sign * .074, .115, .021)
            toe = point(sign * .074, .145, .019)
            parent = "Spine"
        else:
            hip = point(sign * .086, -.138, .228)
            knee = point(sign * .098, -.088, .119)
            ankle = point(sign * .093, -.149, .025)
            toe = point(sign * .093, -.088, .021)
            parent = "Pelvis"
        upper = name + ".Upper"
        lower = name + ".Lower"
        foot = name + ".Foot"
        self.add_bone(upper, hip, knee, parent)
        self.add_bone(lower, knee, ankle, upper)
        self.add_bone(foot, ankle, toe, lower)
        self.limbs[name] = (hip, knee, ankle, toe, upper, lower, foot, sign, fore)

    def create_rig(self):
        skeleton = bpy.data.armatures.new("ARM_RedSquirrel")
        self.rig = bpy.data.objects.new("RIG_RedSquirrel", skeleton)
        self.collection.objects.link(self.rig)
        bpy.context.view_layer.objects.active = self.rig
        self.rig.select_set(True)
        self.rig.show_in_front = True
        bpy.ops.object.mode_set(mode="EDIT")
        for name, (start, end, parent) in self.bones.items():
            bone = skeleton.edit_bones.new(name)
            bone.head, bone.tail = start, end
            if parent:
                bone.parent = skeleton.edit_bones[parent]
        bpy.ops.object.mode_set(mode="OBJECT")
        self.rig.display_type = "WIRE"
        self.rig["forward_axis"] = "-Y (glTF +Z)"
        self.rig["species_id"] = "RedSquirrel"
        self.rig["state_clips"] = "Idle -> IdleToWalk -> Walk; Walk -> WalkToIdle -> Idle"
        self.rest = {b.name: b.matrix_local.copy() for b in skeleton.bones}

    def skin(self, name, vertices, faces, weights, materials):
        mesh = bpy.data.meshes.new(PART + name)
        mesh.from_pydata(vertices, [], faces)
        mesh.update()
        obj = bpy.data.objects.new(mesh.name, mesh)
        self.collection.objects.link(obj)
        obj.parent = self.rig
        obj["part_id"] = name
        indices = {}
        for polygon, mat_index in zip(mesh.polygons, materials):
            if mat_index not in indices:
                indices[mat_index] = len(mesh.materials)
                mesh.materials.append(self.palette[mat_index])
            polygon.material_index = indices[mat_index]
            polygon.use_smooth = True
        groups = {}
        for index, influence in enumerate(weights):
            for bone, weight in influence.items():
                if bone not in groups:
                    groups[bone] = obj.vertex_groups.new(name=bone)
                groups[bone].add([index], weight, "REPLACE")
        if name in {"Torso", "BrushTail", "Cranium", "Muzzle"} or name.endswith("_Leg"):
            bpy.context.view_layer.objects.active = obj
            contour = obj.modifiers.new("Rounded coat silhouette", "SUBSURF")
            contour.levels = 1
            bpy.ops.object.modifier_apply(modifier=contour.name)
            reduce = obj.modifiers.new("Preserve outline", "DECIMATE")
            reduce.ratio = .57
            bpy.ops.object.modifier_apply(modifier=reduce.name)
        deform = obj.modifiers.new("Squirrel skeleton", "ARMATURE")
        deform.object = self.rig
        return obj

    def tube(self, name, rings, sides, band_material, *, axis=None, stagger=0):
        vertices, weights, faces, mats = [], [], [], []
        for row, (center, width, depth, influences) in enumerate(rings):
            before = rings[max(0, row - 1)][0]
            after = rings[min(len(rings) - 1, row + 1)][0]
            tangent = axis if axis is not None else (after - before).normalized()
            lateral = point(1, 0, 0)
            normal = tangent.cross(lateral).normalized()
            lateral = normal.cross(tangent).normalized()
            for column in range(sides):
                angle = TAU * column / sides + stagger * (row % 2)
                offset = lateral * math.cos(angle) * width + normal * math.sin(angle) * depth
                if name == "BrushTail":
                    # Unequal bands of guard hairs soften the outline as the brush bends.
                    offset *= 1 + .075 * math.sin(3 * angle + .72 * row) + .035 * math.cos(5 * angle - row)
                vertices.append(center + offset)
                weights.append(influences)
        faces.append(tuple(reversed(range(sides))))
        mats.append(band_material(0, 0, 0))
        for row in range(len(rings) - 1):
            for column in range(sides):
                offset = row * sides + column
                neighbor = row * sides + (column + 1) % sides
                faces.extend(((offset, neighbor, offset + sides), (neighbor, neighbor + sides, offset + sides)))
                mats.extend((band_material(row, column, 0), band_material(row, column, 1)))
        faces.append(tuple(range(len(vertices) - sides, len(vertices))))
        mats.append(band_material(len(rings) - 2, 0, 0))
        return self.skin(name, vertices, faces, weights, mats)

    def ellipsoid(self, name, center, scale, bone, mat_index, sides=10, angle=0, patch=None):
        """Faceted ellipsoid with optional face colors and a local pitch angle."""
        vertices, faces, mats = [], [], []
        for row in range(1, 5):
            latitude = -math.pi / 2 + math.pi * row / 5
            for column in range(sides):
                theta = TAU * column / sides
                x = math.cos(theta) * math.cos(latitude) * scale[0]
                f = math.sin(theta) * math.cos(latitude) * scale[1]
                z = math.sin(latitude) * scale[2]
                local = point(x, f * math.cos(angle) - z * math.sin(angle),
                              f * math.sin(angle) + z * math.cos(angle))
                vertices.append(center + local)
        bottom = len(vertices)
        vertices += [center + point(0, scale[2] * math.sin(angle), -scale[2] * math.cos(angle)),
                     center + point(0, -scale[2] * math.sin(angle), scale[2] * math.cos(angle))]
        for column in range(sides):
            neighbor = (column + 1) % sides
            faces.append((bottom, column, neighbor))
            mats.append(patch(0, column) if patch else mat_index)
            for row in range(3):
                a, b = row * sides + column, row * sides + neighbor
                faces.extend(((a, a + sides, b), (b, a + sides, b + sides)))
                mats.extend([patch(row + 1, column) if patch else mat_index] * 2)
            faces.append((bottom + 1, 3 * sides + neighbor, 3 * sides + column))
            mats.append(patch(4, column) if patch else mat_index)
        return self.skin(name, vertices, faces, [{bone: 1}] * len(vertices), mats)

    def create_meshes(self):
        torso_rings = [
            (point(0, -.228, .196), .058, .050, {"Pelvis": .88, "Spine": .12}),
            (point(0, -.165, .212), .108, .091, {"Pelvis": .66, "Spine": .34}),
            (point(0, -.094, .229), .137, .122, {"Pelvis": .29, "Spine": .71}),
            (point(0, -.021, .237), .126, .117, {"Spine": 1}),
            (point(0, .055, .241), .096, .089, {"Spine": 1}),
            (point(0, .113, .262), .068, .063, {"Spine": .94, "Head": .06}),
            (point(0, .147, .281), .046, .047, {"Spine": .82, "Head": .18}),
        ]

        def body_color(row, column, triangle):
            if column in (7, 8, 9, 10) or (column in (6, 11) and 0 < row < 5):
                return 3
            return 1 if row >= 2 and column in (1, 3, 4) else 0

        self.tube("Torso", torso_rings, 12, body_color, stagger=.09)
        self.make_head()
        for name, data in self.limbs.items():
            self.make_limb(name, data)
        self.make_tail()

    def make_head(self):
        w = {"Head": 1}
        axis = point(0, 1, 0)
        muzzle_joint = (self.head + point(0, .070, .004), .054, .038, w)
        rings = [
            (self.head + point(0, -.061, .037), .030, .044, w),
            (self.head + point(0, -.028, .043), .083, .077, w),
            (self.head + point(0, .011, .041), .093, .080, w),
            (self.head + point(0, .051, .025), .081, .063, w),
            muzzle_joint,
        ]
        cranium = self.tube("Cranium", rings, 12,
                            lambda row, col, tri: 3 if row >= 2 and 6 <= col <= 11 else 1, axis=axis)
        self.tube("Muzzle", [
            muzzle_joint,
            (self.head + point(0, .088, -.003), .028, .024, w),
            (self.head + point(0, .099, -.005), .016, .014, w),
        ], 12, lambda row, col, tri: 3 if 6 <= col <= 11 or row else 1, axis=axis)
        self.ellipsoid("Nose", self.head + point(0, .102, -.001), (.016, .010, .010), "Head", 5, sides=8)
        self.ellipsoid("LowerLip", self.head + point(0, .096, -.021), (.019, .012, .004), "Head", 5, sides=8)
        surface = BVHTree.FromPolygons([v.co for v in cranium.data.vertices],
                                       [list(p.vertices) for p in cranium.data.polygons])
        for side, sign in (("L", 1), ("R", -1)):
            self.ellipsoid("Cheek_" + side, self.head + point(sign * .044, .058, -.015),
                           (.022, .030, .017), "Head", 3, sides=8)
            self.face_mark("EyeRim_" + side, sign, surface, .045, .049, .016, .017, .0016, 8)
            self.face_mark("Eye_" + side, sign, surface, .045, .050, .014, .015, .0024, 6, bulge=.0026)
            self.face_mark("EyeCatchlight_" + side, sign, surface, .050, .056, .0028, .0028, .0057, 7)
            self.make_ear(side, sign)

    def face_mark(self, name, sign, surface, center_f, center_z, radius_f, radius_z, depth, mat, *, bulge=0):
        """Seat facial markings against the head facets without a protruding eyeball."""
        count = 12
        rings = (.35, .68, 1.0)
        coords = [(center_f, center_z, 0)]
        for radius in rings:
            coords += [(center_f + radius * radius_f * math.cos(TAU * i / count),
                        center_z + radius * radius_z * math.sin(TAU * i / count), radius) for i in range(count)]
        vertices = []
        for face_f, face_z, radius in coords:
            start = self.head + point(sign * .24, face_f, face_z)
            position, _, _, _ = surface.ray_cast(start, point(-sign, 0, 0))
            if position is None:
                raise ValueError(f"{name} falls outside the cranium")
            vertices.append(position + point(sign * (depth + bulge * (1 - radius * radius)), 0, 0))
        faces = [(0, 1 + i, 1 + (i + 1) % count) for i in range(count)]
        for row in range(len(rings) - 1):
            for i in range(count):
                a = 1 + row * count + i
                b = 1 + row * count + (i + 1) % count
                faces += [(a, a + count, b), (b, a + count, b + count)]
        if sign > 0:
            faces = [tuple(reversed(face)) for face in faces]
        self.skin(name, vertices, faces, [{"Head": 1}] * len(vertices), [mat] * len(faces))

    def make_ear(self, side, sign):
        bone = "Ear." + side
        base, tip = self.ears[bone]
        profile = [(-.018, .02), (-.025, .34), (-.016, .65), (-.010, 1.04),
                   (.003, .81), (.019, .97), (.013, .64), (.024, .33), (.014, .03)]
        if sign < 0:
            profile = [(-x, z) for x, z in reversed(profile)]
        verts = [base.lerp(tip, height) + point(x, 0, 0) for x, height in profile]
        front, back = len(verts), len(verts) + 1
        verts += [base.lerp(tip, .45) + point(0, .014, 0),
                  base.lerp(tip, .31) + point(0, -.016, 0)]
        faces, colors = [], []
        for index, (_, height) in enumerate(profile):
            nxt = (index + 1) % len(profile)
            faces += [(front, nxt, index), (back, index, nxt)]
            dark_tip = height >= .64 and profile[nxt][1] >= .64
            colors += [2 if dark_tip else 4, 2 if dark_tip else 0]
        self.skin("Ear_" + side, verts, faces, [{bone: 1}] * len(verts), colors)

    def make_limb(self, name, data):
        hip, knee, ankle, toe, upper, lower, foot, _, fore = data
        upper_weight, lower_weight = {upper: 1}, {lower: 1}
        radii = (.038, .040, .033, .029, .021) if fore else (.047, .079, .070, .049, .031)
        inner_hip = hip.lerp(knee, -.12)
        inner_hip.x *= .68
        sleeve = [(inner_hip, radii[0], radii[0] * .92, upper_weight),
                  (hip.lerp(knee, .27), radii[1], radii[1] * 1.13, upper_weight),
                  (hip.lerp(knee, .73), radii[2], radii[2], {upper: .86, lower: .14}),
                  (knee.lerp(ankle, .12), radii[3], radii[3], {upper: .36, lower: .64}),
                  (knee.lerp(ankle, .67), radii[4], radii[4] * 1.05, lower_weight),
                  (ankle, .016, .017, {lower: .80, foot: .20})]
        part = name.replace(".", "_")
        self.tube(part + "_Leg", sleeve, 9,
                  lambda row, col, tri: 2 if row >= 4 and not fore else int(row < 3 and col in (1, 2, 4)))
        self.make_paw(part, ankle, foot, fore)

    def make_paw(self, name, ankle, bone, fore):
        """A continuous paw with rounded toes separated by narrow grooves."""
        width = .022 if fore else .044
        length = .043 if fore else .080
        drop = .018 if fore else .022
        across = (-1, -.72, -.45, -.34, 0, .34, .45, .72, 1)
        sections = [(-.26, .55, .019), (.19, .81, .021),
                    (.64, 1, .014), (1, .89, .002)]
        vertices = []
        for upper in (True, False):
            for row, (front, spread, top) in enumerate(sections):
                for col, x in enumerate(across):
                    groove = row >= 2 and col in (3, 5)
                    edge = abs(x) > .95
                    y = front - (.085 if row == 3 and groove else 0) - (.09 if row >= 2 and edge else 0)
                    z = top - (.008 if groove else 0) - (.006 if edge else 0)
                    if not upper:
                        z = -drop + (.004 if edge or row == 3 else 0)
                    vertices.append(ankle + point(x * width * spread, y * length, z))
        faces, mats = [], []
        cols = len(across)
        layer = len(sections) * cols

        def quad(a, b, c, d, mat):
            faces.extend(((a, b, c), (a, c, d)))
            mats.extend((mat, mat))

        for row in range(len(sections) - 1):
            for col in range(cols - 1):
                a, b = row * cols + col, row * cols + col + 1
                groove = col in (2, 3, 4, 5) and row == 2
                quad(a, a + cols, b + cols, b, 2 if groove or fore else 0)
                quad(a + layer, b + layer, b + cols + layer, a + cols + layer, 2)
            left, right = row * cols, (row + 1) * cols - 1
            quad(left, left + layer, left + layer + cols, left + cols, 2)
            quad(right, right + cols, right + cols + layer, right + layer, 2)
        tip = layer - cols
        for col in range(cols - 1):
            quad(col, col + 1, col + 1 + layer, col + layer, 2)
            quad(tip + col, tip + col + layer, tip + col + layer + 1, tip + col + 1, 0 if not fore else 2)
        self.skin(name + "_Paw", vertices, faces, [{bone: 1}] * len(vertices), mats)

    def make_tail(self):
        radii = [(.039, .051), (.065, .084), (.105, .115), (.120, .131),
                 (.136, .123), (.148, .122), (.106, .094), (.019, .017)]
        tail_rings = []
        for index, (location, (width, depth)) in enumerate(zip(self.tail_points, radii)):
            after = f"Tail.{min(7, index + 1):02}"
            before = f"Tail.{max(1, index):02}"
            weight = {after: 1} if after == before else {before: .50, after: .50}
            tail_rings.append((location, width, depth, weight))

        def tail_color(row, col, tri):
            if row <= 1:
                return 2 if col in (3, 4, 5, 10) else 0
            if row >= 4 and col in (0, 1, 2, 3, 4, 11):
                return 1
            return 0

        self.tube("BrushTail", tail_rings, 12, tail_color, stagger=.19)

    @staticmethod
    def segmented_knee(hip, target, upper_length, lower_length, pole):
        line = target - hip
        distance = line.length
        maximum = upper_length + lower_length - .0002
        if distance > maximum:
            target = hip + line.normalized() * maximum
            line = target - hip
            distance = line.length
        direction = line / distance
        bend = (pole - direction * direction.dot(pole)).normalized()
        along = (upper_length * upper_length + distance * distance - lower_length * lower_length) / (2 * distance)
        height = math.sqrt(max(0, upper_length * upper_length - along * along))
        return hip + direction * along + bend * height, target

    def world_bone(self, name, start, end):
        rest_head, rest_tip, _ = self.bones[name]
        rotation = (rest_tip - rest_head).rotation_difference(end - start)
        return Matrix.Translation(start) @ rotation.to_matrix().to_4x4() @ self.rest[name].to_quaternion().to_matrix().to_4x4()

    @staticmethod
    def foot_arc(distance, swing_height, stance_ratio, phase):
        phase %= 1
        if phase < stance_ratio:
            return distance * (.5 - phase / stance_ratio), 0, 0
        t = (phase - stance_ratio) / (1 - stance_ratio)
        return distance * (-.5 + t * t * (3 - 2 * t)), swing_height * math.sin(math.pi * t), math.sin(TAU * t)

    def pose(self, sit, gait, phase, *, gait_mix=1, crouch=0, tuck=0, jump_pitch=0):
        wave = math.sin(TAU * phase)
        step = math.sin(2 * TAU * phase)
        lift = math.sin(2 * TAU * phase - math.pi / 2)
        bob = .006 * wave if gait == "idle" else .003 * step if gait == "walk" else .009 * lift
        pelvis = self.spine_head + point(0, -.013 * sit, -.084 * sit + bob * (1 - .6 * sit) - crouch)
        spine_vector = self.shoulder - self.spine_head
        base_pitch = math.atan2(spine_vector.z, forward(spine_vector))
        pitch = base_pitch * (1 - sit) + 1.30 * sit + .026 * step * (1 - sit) + jump_pitch
        shoulder = pelvis + point(0, spine_vector.length * math.cos(pitch), spine_vector.length * math.sin(pitch))
        hip_delta = pelvis - self.spine_head
        spine_delta = spine_vector.rotation_difference(shoulder - pelvis)
        head = shoulder + point(0, .048 - .005 * sit, .045 + .002 * sit)
        head_pitch = -.12 + .19 * sit + .05 * wave
        yaw = .07 * wave * sit
        head_axis = point(yaw, math.cos(head_pitch), math.sin(head_pitch))
        head_rest_dir = self.bones["Head"][1] - self.head
        head_delta = head_rest_dir.rotation_difference(head_axis)
        matrices = {}

        def place(name, start, end):
            matrices[name] = self.world_bone(name, start, end)

        place("Root", *self.bones["Root"][:2])
        place("Pelvis", pelvis, pelvis + point(0, .055, 0))
        place("Spine", pelvis, shoulder)
        place("Head", head, head + head_axis)
        for name, (base, tip) in self.ears.items():
            ear_base = head + head_delta @ (base - self.head)
            ear_vector = head_delta @ (tip - base)
            twitch = .018 * (math.sin(2 * TAU * phase - 1) ** 5) * sit
            place(name, ear_base, ear_base + ear_vector + point(twitch, -.003 * wave * sit, 0))

        for name, (hip, knee, ankle, toe, upper, lower, foot, sign, fore) in self.limbs.items():
            side_phase = 0 if sign > 0 else .50
            if gait == "walk":
                angle = side_phase + (.25 if fore else 0)
                stride, rise, tilt = self.foot_arc(.078, .023 if fore else .035, .67, phase + angle)
            elif gait == "run":
                angle = (.12 if sign < 0 else 0) + (.46 if fore else 0)
                stride, rise, tilt = self.foot_arc(.116, .054 if fore else .077, .42, phase + angle)
            else:
                stride, rise, tilt = 0, 0, 0
            joint_base = pelvis + spine_delta @ (hip - self.spine_head) if fore else hip + hip_delta
            ankle_walk = ankle + point(0, stride * gait_mix + (-.033 if fore else .048) * tuck,
                                       rise * gait_mix + (.078 if fore else .088) * tuck)
            if fore:
                ankle_sit = point(sign * .028, forward(joint_base) + .044 + sign * .004,
                                  joint_base.z - .064 + sign * .003 + .002 * wave)
                pitch_sit = -.77
                pole = point(sign * .70 * sit, -1, 0)
                sideways = -sign * .34 * sit
            else:
                ankle_sit = point(sign * .100, -.105, .025)
                pitch_sit = 0
                pole = point(0, 1, 0)
                sideways = sign * .08 * sit
            ankle_goal = ankle_walk.lerp(ankle_sit, sit)
            knee_goal, ankle_goal = self.segmented_knee(joint_base, ankle_goal, (knee - hip).length,
                                                       (ankle - knee).length, pole)
            foot_pitch = pitch_sit * sit + .23 * tilt * gait_mix * (1 - sit)
            toe_direction = (toe - ankle).length * point(sideways, math.cos(foot_pitch), math.sin(foot_pitch)).normalized()
            place(upper, joint_base, knee_goal)
            place(lower, knee_goal, ankle_goal)
            place(foot, ankle_goal, ankle_goal + toe_direction)

        tail_start = self.tail_points[0] + hip_delta
        tail_start.z += .012 * sit
        for index, (base, tip) in enumerate(zip(self.tail_points, self.tail_points[1:]), 1):
            tail_vector = tip - base
            wag_factor = .11 if gait == "idle" else .11 + .06 * gait_mix
            wag = math.sin(TAU * phase - index * .39) * wag_factor * (.55 + index * .10)
            forward_lean = -.27 + .18 * sit + .09 * math.sin(TAU * phase - index * .45)
            tail_vector = Matrix.Rotation(wag, 3, "Y") @ Matrix.Rotation(forward_lean, 3, "X") @ tail_vector
            place(f"Tail.{index:02}", tail_start, tail_start + tail_vector)
            tail_start += tail_vector
        return matrices

    def transition(self, fraction, backwards):
        if backwards:
            fraction = 1 - fraction
        smooth = fraction * fraction * (3 - 2 * fraction)
        # Lower the chest using the same leg solve as the cyclic clips so the
        # limb lengths and first Walk contact survive the change of stance.
        return self.pose(1 - smooth, "walk", 0, gait_mix=smooth)

    def action(self, name, frame_count, sampler, loop=False, speed=0):
        animation = self.rig.animation_data_create()
        action = bpy.data.actions.new(name)
        action.use_fake_user = True
        action["loop"] = loop
        if speed:
            action["nominal_speed_mps"] = speed
        animation.action = action
        previous = {}
        for frame in range(1, frame_count + 2):
            matrices = sampler((frame - 1) / frame_count)
            for name, (_, _, parent) in self.bones.items():
                matrix = self.rest[name].inverted() @ matrices[name]
                if parent:
                    matrix = self.rest[name].inverted() @ self.rest[parent] @ matrices[parent].inverted() @ matrices[name]
                location, rotation, _ = matrix.decompose()
                if name in previous and rotation.dot(previous[name]) < 0:
                    rotation.negate()
                previous[name] = rotation.copy()
                pose = self.rig.pose.bones[name]
                pose.rotation_mode = "QUATERNION"
                pose.location = location
                pose.rotation_quaternion = rotation
                pose.keyframe_insert(data_path="location", frame=frame, group=name)
                pose.keyframe_insert(data_path="rotation_quaternion", frame=frame, group=name)
        for fcurve in action.layers[0].strips[0].channelbag(animation.action_slot).fcurves:
            for key in fcurve.keyframe_points:
                key.interpolation = "LINEAR"
        return action

    def build_actions(self):
        idle = self.action("Idle", 66, lambda t: self.pose(1, "idle", t), loop=True)
        self.action("Walk", 30, lambda t: self.pose(0, "walk", t), loop=True, speed=.116)
        self.action("Run", 15, self.run_pose, loop=True, speed=.552)
        self.action("IdleToWalk", 11, lambda t: self.transition(t, False))
        self.action("WalkToIdle", 13, lambda t: self.transition(t, True))

        def turn(t, direction):
            angle = direction * math.radians(45) * t * t * (3 - 2 * t)
            rotation = Matrix.Rotation(angle, 4, "Z")
            return {name: rotation @ matrix for name, matrix in self.pose(0, "walk", t).items()}

        self.action("Turn_L45", 20, lambda t: turn(t, 1))
        self.action("Turn_R45", 20, lambda t: turn(t, -1))

        def jump(t):
            release, landing = .22, .76
            air = min(1, max(0, (t - release) / (landing - release)))
            rise = .22 * 4 * air * (1 - air)
            crouch = 0
            if t < release:
                crouch = .045 * math.sin(math.pi * t / release)
            elif t > landing:
                crouch = .033 * math.sin(math.pi * (t - landing) / (1 - landing))
            translation = Matrix.Translation(point(0, 0, rise))
            pose = self.pose(0, "walk", 0, crouch=crouch, tuck=math.sin(math.pi * air),
                             jump_pitch=.26 * math.sin(TAU * air))
            return {name: translation @ matrix for name, matrix in pose.items()}

        self.action("Jump", 23, jump)
        self.rig.animation_data.action = idle
        return idle

    def run_pose(self, phase):
        matrices = self.pose(0, "run", phase)
        # Carry the shorter legs through a brief aerial phase without moving
        # the actor root as contact passes from the rear paws to the forepaws.
        airborne = min(1, max(0, (phase - .59) / .24))
        rise = .019 * math.sin(math.pi * airborne) ** 2
        translation = Matrix.Translation(point(0, 0, rise))
        for name, matrix in matrices.items():
            if name != "Root":
                matrices[name] = translation @ matrix
        return matrices


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.fps = FPS
    scene.frame_start, scene.frame_end = 1, 67
    OUT.mkdir(parents=True, exist_ok=True)
    squirrel = Squirrel()
    coat = [material("Coat%02d" % i, rgb) for i, rgb in enumerate((
        (96, 54, 35), (117, 65, 41), (138, 76, 45), (154, 88, 52),
        (169, 108, 69), (180, 133, 93), (194, 155, 117), (214, 188, 151)))]
    for obj in squirrel.collection.objects:
        if obj.type == "MESH" and (obj.name.endswith(("Torso", "BrushTail", "Cranium", "_Leg"))):
            shade_coat(obj, coat, .044 if obj.name.endswith("BrushTail") else .017)
    squirrel.build_actions()
    scene.frame_set(1)
    for obj in bpy.context.selected_objects:
        obj.select_set(False)
    for area in bpy.context.screen.areas if bpy.context.screen else []:
        if area.type == "VIEW_3D":
            region = area.spaces.active.region_3d
            region.view_distance = 1.75
            region.view_location = point(0, -.05, .31)
            view = point(1, 1.55, .76).to_track_quat("Z", "Y")
            region.view_rotation = view
            area.spaces.active.shading.color_type = "MATERIAL"
            area.spaces.active.overlay.show_extras = False
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT / "RedSquirrel.blend"))
    for obj in squirrel.collection.objects:
        obj.select_set(True)
    bpy.ops.export_scene.gltf(
        filepath=str(OUT / "MOB_RedSquirrel_Rigged.glb"),
        export_format="GLB",
        use_selection=True,
        export_animations=True,
        export_animation_mode="ACTIONS",
        export_frame_range=False,
        export_anim_slide_to_zero=True,
        export_extras=True,
    )


if __name__ == "__main__":
    main()
