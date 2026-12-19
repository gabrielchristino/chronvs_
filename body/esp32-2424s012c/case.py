"""Generate the Chronvs C3 enclosure with Blender in background mode."""

import math
from pathlib import Path
import struct
import sys

import bmesh
import bpy
from mathutils import Vector


OUTPUT_DIR = Path(__file__).resolve().parent

# All dimensions are in millimetres. The dial is viewed from +Z, with 12 at +Y.
CASE_RADIUS = 21.65
MODULE_POCKET_DIAMETER = 39.2
GLASS_OPENING_DIAMETER = 34.6
MODULE_ROTATION = 90  # 0 puts USB at 6 o'clock, 90 puts it at 3 o'clock.
BATTERY_DEPTH = 3.6  # Includes clearance for the 3 mm cell; use 6.6 for the 602030.
MODULE_STACK = 6.0  # Provisional space between battery zone and front seat.
FRONT_LIP = 1.15
BACK_THICKNESS = 2.1
BACK_DIAMETER = 42.4
COLLAR_HEIGHT = 1.8
COLLAR_CLEARANCE = 0.20  # Radial clearance away from the four grip pads.
COLLAR_INTERFERENCE = 0.08  # Radial interference at each grip pad.
COLLAR_INNER_RADIUS = 18.45
STRAP_GAP = 20.25
PIN_Y = 24.65
PIN_Z = 2.7
PIN_BORE = 1.25  # Blind socket for the tip of the metal spring bar.
PIN_DEPTH = 1.4
USB_WIDTH = 12.4
USB_HEIGHT = 6.6
USB_BELOW_SEAT = 3.5
POWER_WIDTH = 7.0
POWER_HEIGHT = 3.4
POWER_OFFSET = -4.0  # Along the side of the unrotated module.
POWER_BELOW_SEAT = 3.5
EPSILON = 0.025
SEAT_Z = BATTERY_DEPTH + MODULE_STACK
FRONT_Z = SEAT_Z + FRONT_LIP


def radial_mesh(name, profile, segments=128, grip_profile=None):
    """Build a solid from ascending (height, radius) rings and flat end caps."""
    vertices = []
    for ring, (z, radius) in enumerate(profile):
        for i in range(segments):
            angle = i * math.tau / segments
            # Four local pads at 45°, 135°, 225° and 315° leave the rest of the lip free.
            pad = max(0, -math.cos(4 * angle)) ** 8 if grip_profile else 0
            actual_radius = radius + (pad * grip_profile[ring] if grip_profile else 0)
            vertices.append((actual_radius * math.cos(angle), actual_radius * math.sin(angle), z))
    faces = [tuple(reversed(range(segments)))]
    for ring in range(len(profile) - 1):
        lower = ring * segments
        upper = lower + segments
        for i in range(segments):
            following = (i + 1) % segments
            faces.append((lower + i, lower + following, upper + following, upper + i))
    faces.append(tuple(range(len(vertices) - segments, len(vertices))))
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    result = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(result)
    return result


def cylinder(name, diameter, start, end, x=0, y=0, segments=48):
    bpy.ops.mesh.primitive_cylinder_add(
        vertices=segments, radius=diameter / 2, depth=end - start,
        location=(x, y, (start + end) / 2),
    )
    result = bpy.context.object
    result.name = name
    return result


def boolean(target, tool, operation='DIFFERENCE'):
    bpy.context.view_layer.objects.active = target
    modifier = target.modifiers.new(tool.name, 'BOOLEAN')
    modifier.operation = operation
    modifier.solver = 'EXACT'
    modifier.object = tool
    bpy.ops.object.modifier_apply(modifier=modifier.name)
    bpy.data.objects.remove(tool, do_unlink=True)


def signed_prism(name, profile, heights, x_sign, y_sign):
    if x_sign * y_sign < 0:
        profile = profile[::-1]
    vertices = [(x_sign * x, y_sign * y, z)
                for z in heights for x, y in profile]
    count = len(profile)
    faces = [tuple(reversed(range(count))), tuple(range(count, 2 * count))]
    for i in range(count):
        following = (i + 1) % count
        faces.append((i, following, count + following, count + i))
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    result = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(result)
    return result


def port(name, width, height, z, local_angle, offset=0):
    """Cut a rounded slot radially from the interior to the outside wall."""
    radius = min(0.9, height / 3)
    profile = []
    for cx, cz, begin in ((width / 2 - radius, height / 2 - radius, 0),
                          (-width / 2 + radius, height / 2 - radius, 90),
                          (-width / 2 + radius, -height / 2 + radius, 180),
                          (width / 2 - radius, -height / 2 + radius, 270)):
        for i in range(9):
            angle = math.radians(begin + i * 90 / 8)
            profile.append((offset + cx + radius * math.cos(angle),
                            z + cz + radius * math.sin(angle)))
    angle = math.radians(local_angle + MODULE_ROTATION)
    sine, cosine = math.sin(angle), math.cos(angle)
    vertices = [(x * cosine + depth * sine, x * sine - depth * cosine, height_z)
                for depth in (16, 30) for x, height_z in profile]
    count = len(profile)
    faces = [tuple(reversed(range(count))), tuple(range(count, 2 * count))]
    for i in range(count):
        following = (i + 1) % count
        faces.append((i, following, count + following, count + i))
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    result = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(result)
    return result


def rounded_profile(profile, trim=0.45):
    """Soften the lug outline while keeping the straight pin seating face."""
    rounded = []
    for i, corner in enumerate(profile):
        before = Vector(profile[i - 1]) - Vector(corner)
        after = Vector(profile[(i + 1) % len(profile)]) - Vector(corner)
        start = before.normalized() * min(trim, before.length / 3)
        end = after.normalized() * min(trim, after.length / 3)
        for step in range(5):
            t = step / 4
            rounded.append(tuple(Vector(corner) + start * (1 - t) ** 2 + end * t ** 2))
    return rounded


def make_body(seat_z=SEAT_Z, case_radius=CASE_RADIUS, ports=None, rear_keyway=None):
    front_z = seat_z + FRONT_LIP
    result = radial_mesh('Corpo', [(0, case_radius - 0.35), (0.4, case_radius),
                                  (front_z - 0.85, case_radius),
                                  (front_z, case_radius - 0.85)])
    # The roots start inside the case and fan out before the parallel pin seats.
    inner = STRAP_GAP / 2
    lug_profile = rounded_profile([
        (inner - 2.95, 18.0), (inner + 7.25, 10.5), (inner + 7.6, 11.9),
        (inner + 7.35, 13.2), (inner + 6.55, 16.0), (inner + 6.1, 21.5),
        (inner + 4.4, 26.6), (inner + 3.4, 27.2), (inner + 0.7, 27.2),
        (inner, 26.5), (inner, 21.7), (inner - 0.2, 20.8),
        (inner - 0.65, 20.3), (inner - 1.3, 20.1), (inner - 2.0, 20.1),
    ])
    for x_sign in (-1, 1):
        for y_sign in (-1, 1):
            boolean(result, signed_prism('Haste', lug_profile, (0, 5.5), x_sign, y_sign), 'UNION')
    boolean(result, cylinder('Cavidade do módulo', MODULE_POCKET_DIAMETER,
                              -EPSILON, seat_z, segments=128))
    boolean(result, radial_mesh('Janela do vidro', [(seat_z - 0.2, GLASS_OPENING_DIAMETER / 2),
                              (front_z - 0.5, GLASS_OPENING_DIAMETER / 2),
                              (front_z + 0.2, GLASS_OPENING_DIAMETER / 2 + 0.7)]))
    if ports is None:
        ports = [('USB-C', USB_WIDTH, USB_HEIGHT, seat_z - USB_BELOW_SEAT, 0, 0),
                 ('Liga/desliga', POWER_WIDTH, POWER_HEIGHT, seat_z - POWER_BELOW_SEAT, 90, POWER_OFFSET)]
    for cut in ports:
        boolean(result, port(*cut))
    if rear_keyway is not None:
        radius, half_angle, height = rear_keyway
        center_angle = MODULE_ROTATION - 90
        angles = [math.radians(center_angle - half_angle + i * 2 * half_angle / 32)
                  for i in range(33)]
        profile = [(0, 0), *((radius * math.cos(a), radius * math.sin(a)) for a in angles)]
        boolean(result, signed_prism('Guia traseira do USB-C', profile, (-EPSILON, height), 1, 1))
    boolean(result, port('Rebaixo para abrir a tampa', 5.4, 1.8,
                          -0.1, 270 - MODULE_ROTATION))
    for x_sign in (-1, 1):
        for y_sign in (-1, 1):
            near = STRAP_GAP / 2 - 0.3
            far = STRAP_GAP / 2 + PIN_DEPTH
            cutter = cylinder('Alojamento do pino', PIN_BORE, near, far)
            cutter.rotation_euler.y = x_sign * math.pi / 2
            cutter.location = (x_sign * (near + far) / 2, y_sign * PIN_Y, PIN_Z)
            boolean(result, cutter)
    return result


def make_back(diameter=BACK_DIAMETER):
    radius = diameter / 2
    collar_radius = MODULE_POCKET_DIAMETER / 2 - COLLAR_CLEARANCE
    pad_height = COLLAR_CLEARANCE + COLLAR_INTERFERENCE
    result = radial_mesh('Tampa', [(-BACK_THICKNESS, radius - 0.5),
                                  (-BACK_THICKNESS + 0.5, radius), (0, radius)])
    collar = radial_mesh('Colar de pressão', [(-0.3, collar_radius), (0.15, collar_radius),
                         (0.65, collar_radius), (1.05, collar_radius),
                         (COLLAR_HEIGHT, collar_radius - 0.35)],
                         grip_profile=(0, 0, pad_height, pad_height, 0))
    boolean(result, collar, 'UNION')
    boolean(result, cylinder('Interior do colar', 2 * COLLAR_INNER_RADIUS,
                              0, COLLAR_HEIGHT + EPSILON, segments=128))
    return result


def validate_and_export(obj, filename):
    mesh = bmesh.new()
    mesh.from_mesh(obj.data)
    try:
        assert mesh.faces, f'{obj.name}: empty mesh'
        assert all(edge.is_manifold and edge.is_contiguous for edge in mesh.edges), obj.name
        unseen = set(mesh.faces)
        frontier = [unseen.pop()]
        while frontier:
            face = frontier.pop()
            for edge in face.edges:
                for neighbor in edge.link_faces:
                    if neighbor in unseen:
                        unseen.remove(neighbor)
                        frontier.append(neighbor)
        assert not unseen, f'{obj.name}: disconnected solids'
        assert mesh.calc_volume(signed=True) > 0, f'{obj.name}: non-positive volume'
    finally:
        mesh.free()
    obj.data.calc_loop_triangles()
    vertices = obj.data.vertices
    minimum_z = min(vertex.co.z for vertex in vertices)
    with (OUTPUT_DIR / filename).open('wb') as output:
        output.write(b'Chronvs C3 - units mm'.ljust(80, b'\0'))
        output.write(struct.pack('<I', len(obj.data.loop_triangles)))
        for triangle in obj.data.loop_triangles:
            coords = [vertices[index].co.copy() for index in triangle.vertices]
            for point in coords:
                point.z -= minimum_z
            output.write(struct.pack('<12fH', *triangle.normal, *coords[0], *coords[1], *coords[2], 0))
    print(f'{filename}: {len(obj.data.loop_triangles)} triangles, closed connected mesh', flush=True)


def preview(body, back):
    def color(obj, rgba):
        obj.color = rgba

    color(body, (0.10, 0.19, 0.16, 1))
    color(back, (0.18, 0.26, 0.23, 1))
    screen = cylinder('Referência do vidro', 34.4, SEAT_Z - 0.65, SEAT_Z + 0.55, segments=128)
    color(screen, (0.035, 0.075, 0.066, 1))
    for index in range(12):
        angle = index * math.tau / 12
        marker = cylinder('Índice', 0.72 if index % 3 else 1.15,
                          SEAT_Z + 0.52, SEAT_Z + 0.61,
                          13 * math.sin(angle), 13 * math.cos(angle), segments=20)
        color(marker, (0.94, 0.74, 0.29, 1))
    for angle, length, width in ((-54, 8.5, 0.75), (54, 11.7, 0.45)):
        rotation = math.radians(angle)
        bpy.ops.mesh.primitive_cube_add(size=1, location=(-math.sin(rotation) * length / 2,
                    math.cos(rotation) * length / 2, SEAT_Z + 0.72))
        hand = bpy.context.object
        hand.scale = (width, length, 0.18)
        hand.rotation_euler.z = rotation
        color(hand, (0.88, 0.81, 0.53, 1))
    for y in (-PIN_Y, PIN_Y):
        pin = cylinder('Pino metálico de referência', 1.65, -STRAP_GAP / 2, STRAP_GAP / 2)
        pin.rotation_euler.y = math.pi / 2
        pin.location = (0, y, PIN_Z)
        color(pin, (0.54, 0.59, 0.57, 1))
    back.location = (0, 0, -5.2)
    bpy.ops.object.camera_add(location=(71, -82, 85))
    camera = bpy.context.object
    camera.rotation_euler = (Vector((0, 0, 1.7)) - camera.location).to_track_quat('-Z', 'Y').to_euler()
    camera.data.type = 'ORTHO'
    camera.data.ortho_scale = 71
    scene = bpy.context.scene
    scene.camera = camera
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.display.shading.light = 'STUDIO'
    scene.display.shading.color_type = 'OBJECT'
    scene.display.shading.show_cavity = True
    scene.display.shading.cavity_type = 'BOTH'
    scene.display.shading.background_type = 'WORLD'
    scene.world.color = (0.32, 0.35, 0.33)
    scene.render.resolution_x = 1080
    scene.render.resolution_y = 950
    scene.render.resolution_percentage = 100
    scene.render.filepath = str(OUTPUT_DIR / 'preview-v1.png')
    bpy.ops.render.render(write_still=True)


def main():
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.object.delete(use_global=False)
    body = make_body()
    back = make_back()
    validate_and_export(body, 'corpo-v1.stl')
    validate_and_export(back, 'tampa-v1.stl')
    if '--preview' in sys.argv:
        preview(body, back)


if __name__ == '__main__':
    main()
