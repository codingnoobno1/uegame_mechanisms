"""Headless Blender 4.0 Generator — Indian Right-Hand-Drive (RHD) 4-Door Hero Sedan Rig.

Produces a clean, commercially unencumbered, strictly positive-scale (+1,+1,+1)
UE 5.3.2 Chaos-ready Skeletal Mesh FBX (`SKM_TricityHeroSedan_RHD.fbx`):
  - Coordinate alignment: +X Forward, +Y Right (Driver side = +Y for Indian RHD!), +Z Up
  - Zero negative-scale mirroring anywhere on geometry, bones, or physics hulls
  - Complete exterior shell + transparent glass + full 3D RHD cabin interior
  - Exact TricityVehicleInteraction bone hierarchy:
      chassis (root)
        ├── wheel_fl, wheel_fr, wheel_rl, wheel_rr  (radius = 0.34 m)
        ├── door_fr, door_fl, door_rr, door_rl      (hinged at A/B pillars)
        ├── steering_wheel                          (RHD right side: Y = +0.38 m)
        ├── gear_shifter                            (center console: Y = 0.0 m)
        └── pedal_accel, pedal_brake, pedal_clutch  (RHD right footwell: Y = +0.38 m)
  - 9 clean PBR material slots ready for UE 5.3.2 dynamic headlight/brake/indicator overrides:
      M_Sedan_Body, M_Sedan_Trim, M_Sedan_Glass, M_Sedan_Interior,
      M_Sedan_Headlight, M_Sedan_BrakeLight, M_Sedan_IndicatorL, M_Sedan_IndicatorR,
      M_Sedan_Tire, M_Sedan_Alloy

Also serves as the blueprint & fallback until Epic City Sample `vehicle02_Car` / `vehicle05_Car`
is staged in D:/uegame/GameplayResearch/VehicleSources/.
"""
import math
import os
import sys
import bpy
import bmesh
from mathutils import Matrix, Vector

OUT_FBX = r"D:\uegame\amityhorror\WorldCompiler\WorldData\Vehicles\SKM_TricityHeroSedan_RHD.fbx"
os.makedirs(os.path.dirname(OUT_FBX), exist_ok=True)

# Reset scene completely
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
scene.unit_settings.scale_length = 0.01


def make_mat(name, rgba, metallic=0.0, roughness=0.4, emission=0.0, alpha=1.0):
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = rgba
        bsdf.inputs["Metallic"].default_value = metallic
        bsdf.inputs["Roughness"].default_value = roughness
        if "Alpha" in bsdf.inputs:
            bsdf.inputs["Alpha"].default_value = alpha
        if emission > 0.0 and "Emission Strength" in bsdf.inputs:
            bsdf.inputs["Emission Color"].default_value = rgba
            bsdf.inputs["Emission Strength"].default_value = emission
    return mat


MATS = {
    "body": make_mat("M_Sedan_Body", (0.12, 0.17, 0.26, 1.0), metallic=0.82, roughness=0.22),
    "trim": make_mat("M_Sedan_Trim", (0.04, 0.04, 0.05, 1.0), metallic=0.25, roughness=0.55),
    "glass": make_mat("M_Sedan_Glass", (0.08, 0.14, 0.18, 1.0), metallic=0.1, roughness=0.06, alpha=0.35),
    "interior": make_mat("M_Sedan_Interior", (0.14, 0.12, 0.11, 1.0), metallic=0.0, roughness=0.72),
    "seat": make_mat("M_Sedan_Seat", (0.18, 0.14, 0.12, 1.0), metallic=0.0, roughness=0.68),
    "headlight": make_mat("M_Sedan_Headlight", (0.98, 0.96, 0.88, 1.0), metallic=0.1, roughness=0.08, emission=2.5),
    "brakelight": make_mat("M_Sedan_BrakeLight", (0.75, 0.04, 0.03, 1.0), metallic=0.1, roughness=0.15, emission=1.2),
    "ind_l": make_mat("M_Sedan_IndicatorL", (0.95, 0.48, 0.04, 1.0), metallic=0.1, roughness=0.2, emission=0.2),
    "ind_r": make_mat("M_Sedan_IndicatorR", (0.95, 0.48, 0.04, 1.0), metallic=0.1, roughness=0.2, emission=0.2),
    "tire": make_mat("M_Sedan_Tire", (0.025, 0.025, 0.028, 1.0), metallic=0.0, roughness=0.86),
    "alloy": make_mat("M_Sedan_Alloy", (0.76, 0.78, 0.80, 1.0), metallic=0.92, roughness=0.20),
}
MAT_ORDER = list(MATS.keys())
MAT_INDEX = {k: i for i, k in enumerate(MAT_ORDER)}


# Note: In Blender FBX export with forward='X', up='Z' (or default FBX -Y/+Z converted to UE),
# let's author directly in UE-aligned axes: +X = Forward, -Y in Blender = +Y Right in UE?
# WAIT: Let's verify Blender -> UE5 FBX axis mapping!
# In Blender: right-handed (+X East/Forward, +Y Left, +Z Up).
# When exporting FBX from Blender to Unreal Engine 5.3 with axis_forward='X', axis_up='Z':
#   UE +X = Blender +X (Forward)
#   UE +Y (Right) = Blender -Y!
#   UE +Z (Up) = Blender +Z!
# Let's author using a helper `ue_pt(x, y_right, z)` -> Blender `(x, -y_right, z)` so EVERY
# UE coordinate (+X Forward, +Y Right = RHD Driver Side, +Z Up) maps 100% identically inside UE 5.3.2!
def ue_to_bl(x, y_ue_right, z):
    return Vector((x, -y_ue_right, z))


# Build single combined mesh with vertex groups (one group per bone, crisp rigid weights = 1.0)
bm = bmesh.new()
vg_layer = bm.verts.layers.deform.new()

BONE_NAMES = [
    "chassis",
    "wheel_fl", "wheel_fr", "wheel_rl", "wheel_rr",
    "door_fr", "door_fl", "door_rr", "door_rl",
    "steering_wheel", "gear_shifter",
    "pedal_accel", "pedal_brake", "pedal_clutch",
]
BONE_IDX = {n: i for i, n in enumerate(BONE_NAMES)}


def add_box(cx, cy_right, cz, sx, sy, sz, mat_key, bone_name, rot_euler=(0.0, 0.0, 0.0)):
    """Add an oriented box specified in UE coordinates (x=Fwd, y=Right, z=Up, metres)."""
    m_scale = Matrix.Diagonal((sx, sy, sz, 1.0))
    # Convert UE rot (roll, pitch, yaw) to Blender
    m_rot = Matrix.Rotation(-rot_euler[2], 4, 'Z') @ Matrix.Rotation(rot_euler[1], 4, 'Y') @ Matrix.Rotation(rot_euler[0], 4, 'X')
    m_tr = Matrix.Translation(ue_to_bl(cx, cy_right, cz))
    xform = m_tr @ m_rot @ m_scale
    res = bmesh.ops.create_cube(bm, size=1.0, matrix=xform)
    bidx = BONE_IDX[bone_name]
    midx = MAT_INDEX[mat_key]
    vset = set(res["verts"])
    for v in vset:
        v[vg_layer][bidx] = 1.0
    for f in bm.faces:
        if all(v in vset for v in f.verts):
            f.material_index = midx


def add_cylinder_y(cx, cy_right, cz, radius, width, segs, mat_key, bone_name):
    """Cylinder aligned along Y axis (for wheels & hubs)."""
    m_rot = Matrix.Rotation(math.pi * 0.5, 4, 'X')
    m_tr = Matrix.Translation(ue_to_bl(cx, cy_right, cz))
    res = bmesh.ops.create_cone(
        bm, cap_ends=True, cap_tris=False, segments=segs,
        radius1=radius, radius2=radius, depth=width, matrix=m_tr @ m_rot
    )
    bidx = BONE_IDX[bone_name]
    midx = MAT_INDEX[mat_key]
    vset = set(res["verts"])
    for v in vset:
        v[vg_layer][bidx] = 1.0
    for f in bm.faces:
        if all(v in vset for v in f.verts):
            f.material_index = midx


def add_torus_steering(cx, cy_right, cz, major_r, minor_r, tilt_rad, mat_key, bone_name):
    """Add a sculpted RHD steering wheel ring + 3 spokes facing driver (-X/+Z tilted)."""
    n_maj = 24
    n_min = 8
    bidx = BONE_IDX[bone_name]
    midx = MAT_INDEX[mat_key]
    m_rot = Matrix.Rotation(tilt_rad, 4, 'Y')
    m_tr = Matrix.Translation(ue_to_bl(cx, cy_right, cz))
    xform = m_tr @ m_rot

    rings = []
    for i in range(n_maj):
        a = 2.0 * math.pi * i / n_maj
        ca, sa = math.cos(a), math.sin(a)
        ring = []
        for j in range(n_min):
            b = 2.0 * math.pi * j / n_min
            cb, sb = math.cos(b), math.sin(b)
            # Ring lies in Y-Z plane (normal along X)
            ly = (major_r + minor_r * cb) * ca
            lz = (major_r + minor_r * cb) * sa
            lx = minor_r * sb
            v = bm.verts.new(xform @ Vector((lx, ly, lz)))
            v[vg_layer][bidx] = 1.0
            ring.append(v)
        rings.append(ring)

    for i in range(n_maj):
        r0 = rings[i]
        r1 = rings[(i + 1) % n_maj]
        for j in range(n_min):
            jn = (j + 1) % n_min
            f = bm.faces.new((r0[j], r1[j], r1[jn], r0[jn]))
            f.material_index = midx

    # Center hub & 3 spokes
    add_box(cx, cy_right, cz, 0.06, 0.11, 0.11, "trim", bone_name, (0.0, tilt_rad, 0.0))
    add_box(cx, cy_right, cz, 0.03, major_r * 1.9, 0.035, "alloy", bone_name, (0.0, tilt_rad, 0.0))
    add_box(cx, cy_right, cz - major_r * 0.45, 0.03, 0.04, major_r * 0.9, "alloy", bone_name, (0.0, tilt_rad, 0.0))


# ============================================================================
# 1. CHASSIS & EXTERIOR BODY (4.56 m long x 1.82 m wide x 1.44 m tall Indian Sedan)
# ============================================================================
# Floor pan & structural sills (leaves open door apertures for walkable/visible 3D cabin!)
add_box(0.0, 0.0, 0.28, 4.30, 1.72, 0.10, "trim", "chassis")
add_box(0.0, 0.84, 0.36, 2.25, 0.12, 0.14, "body", "chassis")   # Right rocker sill
add_box(0.0, -0.84, 0.36, 2.25, 0.12, 0.14, "body", "chassis")  # Left rocker sill

# Front engine bay, hood, bumper, grille, fenders (X = +1.05 .. +2.28)
add_box(1.66, 0.0, 0.58, 1.24, 1.78, 0.48, "body", "chassis")
add_box(1.62, 0.0, 0.84, 1.18, 1.68, 0.06, "body", "chassis", (0.0, 0.07, 0.0))  # sloped hood
add_box(2.26, 0.0, 0.42, 0.14, 1.80, 0.30, "trim", "chassis")                    # front bumper
add_box(2.27, 0.0, 0.62, 0.08, 0.86, 0.18, "trim", "chassis")                    # radiator grille
# Headlights & front indicators
add_box(2.24, 0.66, 0.68, 0.10, 0.32, 0.12, "headlight", "chassis")
add_box(2.24, -0.66, 0.68, 0.10, 0.32, 0.12, "headlight", "chassis")
add_box(2.24, 0.84, 0.66, 0.08, 0.10, 0.10, "ind_r", "chassis")
add_box(2.24, -0.84, 0.66, 0.08, 0.10, 0.10, "ind_l", "chassis")

# Rear trunk, quarter panels, rear bumper, brake lights, rear indicators (X = -2.26 .. -1.05)
add_box(-1.66, 0.0, 0.64, 1.20, 1.78, 0.56, "body", "chassis")
add_box(-2.25, 0.0, 0.44, 0.14, 1.80, 0.30, "trim", "chassis")
add_box(-2.24, 0.64, 0.74, 0.08, 0.34, 0.12, "brakelight", "chassis")
add_box(-2.24, -0.64, 0.74, 0.08, 0.34, 0.12, "brakelight", "chassis")
add_box(-2.24, 0.84, 0.74, 0.08, 0.10, 0.10, "ind_r", "chassis")
add_box(-2.24, -0.84, 0.74, 0.08, 0.10, 0.10, "ind_l", "chassis")

# Roof & A / B / C pillars (framing real open door bays so interior is 100% visible!)
add_box(-0.12, 0.0, 1.42, 1.84, 1.44, 0.06, "body", "chassis")
for side in (1.0, -1.0):
    # A-pillar (sloped)
    add_box(0.92, side * 0.76, 1.14, 0.09, 0.08, 0.62, "body", "chassis", (0.0, -0.45, 0.0))
    # B-pillar (vertical center post between front & rear doors)
    add_box(-0.10, side * 0.78, 1.12, 0.11, 0.08, 0.60, "trim", "chassis")
    # C-pillar (sloped rear)
    add_box(-1.12, side * 0.76, 1.14, 0.12, 0.08, 0.62, "body", "chassis", (0.0, 0.48, 0.0))
    # Roof side rail
    add_box(-0.12, side * 0.72, 1.40, 1.88, 0.08, 0.07, "body", "chassis")

# Front windshield & rear glass (semi-transparent so interior & driver are clearly visible!)
add_box(0.96, 0.0, 1.14, 0.04, 1.44, 0.68, "glass", "chassis", (0.0, -0.58, 0.0))
add_box(-1.14, 0.0, 1.15, 0.04, 1.42, 0.64, "glass", "chassis", (0.0, 0.60, 0.0))

# ============================================================================
# 2. COMPLETE 3D RIGHT-HAND-DRIVE (RHD) CABIN INTERIOR (Driver on +Y Right!)
# ============================================================================
# Full-width dashboard + RHD instrument binnacle strictly on +Y RIGHT side!
add_box(0.84, 0.0, 0.80, 0.44, 1.56, 0.30, "interior", "chassis")
add_box(0.82, 0.40, 0.96, 0.30, 0.46, 0.12, "trim", "chassis")       # RHD gauge cluster hood (+Y)
add_box(0.68, 0.0, 0.84, 0.04, 0.26, 0.16, "headlight", "chassis")   # Infotainment GPS screen (center)
# Center console tunnel & armrest
add_box(0.10, 0.0, 0.50, 1.55, 0.28, 0.32, "interior", "chassis")
# Steering column on RHD +Y RIGHT side (Y = +0.40 m)
add_box(0.64, 0.40, 0.86, 0.28, 0.09, 0.09, "trim", "chassis", (0.0, -0.32, 0.0))

# 4 Sculpted Seats: FR (RHD Driver +Y), FL (Front Passenger -Y), RR (+Y), RL (-Y)
SEAT_POS = [
    (0.08, 0.42),   # FR Driver (+Y)
    (0.08, -0.42),  # FL Front Passenger (-Y)
    (-0.74, 0.42),  # RR Rear Right
    (-0.74, -0.42), # RL Rear Left
]
for sx, sy in SEAT_POS:
    add_box(sx, sy, 0.44, 0.48, 0.48, 0.12, "seat", "chassis")                      # cushion
    add_box(sx - 0.22, sy, 0.78, 0.11, 0.46, 0.62, "seat", "chassis", (0.0, -0.16, 0.0))  # backrest
    add_box(sx - 0.26, sy, 1.14, 0.09, 0.22, 0.18, "seat", "chassis")               # headrest

# ============================================================================
# 3. RIGGED RHD STEERING WHEEL, GEAR SHIFTER & 3 PEDALS (+Y Right Footwell!)
# ============================================================================
STEER_POS = (0.48, 0.40, 0.90)  # UE: X=+48cm, Y=+40cm (RIGHT = RHD Driver!), Z=+90cm
add_torus_steering(STEER_POS[0], STEER_POS[1], STEER_POS[2], 0.175, 0.020, -0.35, "trim", "steering_wheel")

SHIFTER_POS = (0.36, 0.0, 0.68)
add_box(SHIFTER_POS[0], SHIFTER_POS[1], SHIFTER_POS[2] + 0.06, 0.035, 0.035, 0.14, "alloy", "gear_shifter", (0.0, -0.10, 0.0))
add_box(SHIFTER_POS[0] - 0.01, SHIFTER_POS[1], SHIFTER_POS[2] + 0.14, 0.055, 0.055, 0.055, "trim", "gear_shifter")

# RHD Pedals in right footwell (+Y): Accelerator (outermost +0.52), Brake (+0.40), Clutch (+0.28)
PEDAL_ACCEL = (0.86, 0.52, 0.42)
PEDAL_BRAKE = (0.86, 0.40, 0.44)
PEDAL_CLUTCH = (0.86, 0.28, 0.44)
add_box(*PEDAL_ACCEL, 0.03, 0.05, 0.14, "alloy", "pedal_accel", (0.0, -0.35, 0.0))
add_box(*PEDAL_BRAKE, 0.03, 0.07, 0.10, "alloy", "pedal_brake", (0.0, -0.30, 0.0))
add_box(*PEDAL_CLUTCH, 0.03, 0.06, 0.10, "alloy", "pedal_clutch", (0.0, -0.30, 0.0))

# ============================================================================
# 4. FOUR HINGED DOORS (door_fr, door_fl, door_rr, door_rl)
# ============================================================================
DOOR_DEFS = [
    ("door_fr",  1.0,  0.42, 1.00, 0.94),  # Front Right (Driver RHD)
    ("door_fl", -1.0,  0.42, 1.00, 0.94),  # Front Left (Passenger)
    ("door_rr",  1.0, -0.58, 0.96, -0.10), # Rear Right
    ("door_rl", -1.0, -0.58, 0.96, -0.10), # Rear Left
]
for dname, side, cx, length_x, _hinge_x in DOOR_DEFS:
    y_out = side * 0.87
    # Lower painted door skin + interior trim + window glass + exterior door handle + side mirror (front)
    add_box(cx, y_out, 0.64, length_x, 0.08, 0.52, "body", dname)
    add_box(cx, y_out - side * 0.05, 0.64, length_x - 0.06, 0.04, 0.46, "interior", dname)
    add_box(cx, y_out - side * 0.02, 1.12, length_x - 0.10, 0.03, 0.42, "glass", dname)
    add_box(cx - 0.28, y_out + side * 0.05, 0.80, 0.16, 0.04, 0.04, "alloy", dname)  # door handle
    if dname in ("door_fr", "door_fl"):
        add_box(cx + 0.34, y_out + side * 0.12, 0.92, 0.10, 0.18, 0.09, "body", dname)  # side mirror

# ============================================================================
# 5. FOUR SCULPTED WHEELS (Radius = 0.34 m, exact Chaos wheel placement)
# ============================================================================
WHEEL_R = 0.34
WHEEL_W = 0.23
WHEEL_DEFS = [
    ("wheel_fl",  1.42, -0.82, WHEEL_R),
    ("wheel_fr",  1.42,  0.82, WHEEL_R),
    ("wheel_rl", -1.36, -0.82, WHEEL_R),
    ("wheel_rr", -1.36,  0.82, WHEEL_R),
]
for wname, wx, wy, wz in WHEEL_DEFS:
    add_cylinder_y(wx, wy, wz, WHEEL_R, WHEEL_W, 24, "tire", wname)
    add_cylinder_y(wx, wy, wz, WHEEL_R * 0.62, WHEEL_W + 0.015, 16, "alloy", wname)
    # 5 spokes for clear visual wheel spin verification
    for sp in range(5):
        a = 2.0 * math.pi * sp / 5.0
        add_box(
            wx + math.cos(a) * 0.09, wy + (0.09 if wy > 0 else -0.09), wz + math.sin(a) * 0.09,
            0.16, 0.03, 0.035, "trim", wname, (0.0, a, 0.0)
        )

# Create Mesh Object
mesh_data = bpy.data.meshes.new("SM_TricityHeroSedan_RHD_Mesh")
bm.to_mesh(mesh_data)
bm.free()

for mk in MAT_ORDER:
    mesh_data.materials.append(MATS[mk])

mesh_obj = bpy.data.objects.new("TricityHeroSedan_RHD", mesh_data)
scene.collection.objects.link(mesh_obj)
for bname in BONE_NAMES:
    mesh_obj.vertex_groups.new(name=bname)

# ============================================================================
# 6. ARMATURE (Strictly Positive Scale +1,+1,+1, Clean UE5 Hierarchy)
# ============================================================================
arm_data = bpy.data.armatures.new("SK_TricityHeroSedan_RHD_Armature")
arm_obj = bpy.data.objects.new("SK_TricityHeroSedan_RHD", arm_data)
scene.collection.objects.link(arm_obj)
bpy.context.view_layer.objects.active = arm_obj
bpy.ops.object.mode_set(mode='EDIT')

ebones = arm_data.edit_bones


def make_bone(name, head_ue, tail_ue, parent_name=None):
    b = ebones.new(name)
    b.head = ue_to_bl(*head_ue) * 100.0
    b.tail = ue_to_bl(*tail_ue) * 100.0
    if parent_name:
        b.parent = ebones[parent_name]
    return b


make_bone("chassis", (0.0, 0.0, 0.0), (0.5, 0.0, 0.0), None)
for wname, wx, wy, wz in WHEEL_DEFS:
    make_bone(wname, (wx, wy, wz), (wx + 0.25, wy, wz), "chassis")

# Door hinge pivots at front edge of each door (A-pillar / B-pillar) with Z-up hinge axis
make_bone("door_fr", (0.92,  0.87, 0.64), (0.92,  0.87, 0.94), "chassis")
make_bone("door_fl", (0.92, -0.87, 0.64), (0.92, -0.87, 0.94), "chassis")
make_bone("door_rr", (-0.10,  0.87, 0.64), (-0.10,  0.87, 0.94), "chassis")
make_bone("door_rl", (-0.10, -0.87, 0.64), (-0.10, -0.87, 0.94), "chassis")

make_bone("steering_wheel", STEER_POS, (STEER_POS[0] + 0.20, STEER_POS[1], STEER_POS[2] - 0.07), "chassis")
make_bone("gear_shifter", SHIFTER_POS, (SHIFTER_POS[0], SHIFTER_POS[1], SHIFTER_POS[2] + 0.20), "chassis")
make_bone("pedal_accel", PEDAL_ACCEL, (PEDAL_ACCEL[0], PEDAL_ACCEL[1], PEDAL_ACCEL[2] - 0.14), "chassis")
make_bone("pedal_brake", PEDAL_BRAKE, (PEDAL_BRAKE[0], PEDAL_BRAKE[1], PEDAL_BRAKE[2] - 0.14), "chassis")
make_bone("pedal_clutch", PEDAL_CLUTCH, (PEDAL_CLUTCH[0], PEDAL_CLUTCH[1], PEDAL_CLUTCH[2] - 0.14), "chassis")

bpy.ops.object.mode_set(mode='OBJECT')

# Bake native Unreal Engine centimeter geometry directly into mesh vertices (+100 cm/m, strictly positive scale!)
mesh_data.transform(Matrix.Scale(100.0, 4))
mesh_data.update()
xs = [v.co.x for v in mesh_data.vertices]
ys = [v.co.y for v in mesh_data.vertices]
zs = [v.co.z for v in mesh_data.vertices]
print(f"BAKED_UE_CM_BOUNDS: X=[{min(xs):.1f}, {max(xs):.1f}] Y=[{min(ys):.1f}, {max(ys):.1f}] Z=[{min(zs):.1f}, {max(zs):.1f}]")

# Parent mesh to armature with Armature modifier
mesh_obj.parent = arm_obj
mod = mesh_obj.modifiers.new(name="Armature", type='ARMATURE')
mod.object = arm_obj

# Ensure strictly positive unit transforms
for obj in (arm_obj, mesh_obj):
    obj.location = (0.0, 0.0, 0.0)
    obj.rotation_euler = (0.0, 0.0, 0.0)
    obj.scale = (1.0, 1.0, 1.0)

# Export clean UE 5.3.2 Skeletal Mesh FBX
bpy.ops.object.select_all(action='DESELECT')
arm_obj.select_set(True)
mesh_obj.select_set(True)
bpy.context.view_layer.objects.active = arm_obj

bpy.ops.export_scene.fbx(
    filepath=OUT_FBX,
    use_selection=True,
    global_scale=1.0,
    apply_unit_scale=False,
    apply_scale_options='FBX_SCALE_NONE',
    axis_forward='X',
    axis_up='Z',
    object_types={'ARMATURE', 'MESH'},
    use_mesh_modifiers=False,
    mesh_smooth_type='FACE',
    add_leaf_bones=False,
    primary_bone_axis='X',
    secondary_bone_axis='Y',
    armature_nodetype='NULL',
    bake_anim=False,
)
print(f"EXPORTED_RHD_HERO_SEDAN_FBX: {OUT_FBX} ({os.path.getsize(OUT_FBX)} bytes, {len(mesh_data.vertices)} verts, {len(mesh_data.polygons)} polys, {len(BONE_NAMES)} bones)")
