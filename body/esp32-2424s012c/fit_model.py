"""Build and check the C3 assembly in the Chronvs case."""

import math
from pathlib import Path
import runpy
import sys

import bpy
from mathutils import Vector


OUTPUT = Path(__file__).resolve().parent
CASE = runpy.run_path(str(OUTPUT / 'case.py'))
GLASS_DIAMETER = 37.0  # Provisional. The drawing gives the module width, not the lens OD.
GLASS_THICKNESS = 0.90
ACTIVE_DIAMETER = 32.4  # Guition: effective area.
V1 = '--v1' in sys.argv
SEAT_Z = CASE['SEAT_Z'] + (0 if V1 else 1.0)
GLASS_TOP = SEAT_Z - 0.15
LCD_DIAMETER = 34.4
PCB_TOP = GLASS_TOP - 3.0
PCB_BOTTOM = PCB_TOP - 1.0
USB_X = -2.6  # Scaled from the teardown rear photo, mirrored into front coordinates.
USB_FACE = -19.25
USB_BODY = (8.9, 7.0, 3.2)
POWER_Y = 0.5
POWER_FACE = -18.2
ANGLE = math.radians(CASE['MODULE_ROTATION'])
USB_Z = PCB_BOTTOM - USB_BODY[2] / 2
POWER_Z = PCB_BOTTOM - 0.95


def collection(name):
    group = bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(group)
    return group


def place(obj, group, color):
    for old_group in list(obj.users_collection):
        old_group.objects.unlink(obj)
    group.objects.link(obj)
    obj.color = (*color, 1)
    return obj


def board_part(obj, group, color):
    x, y = obj.location.x, obj.location.y
    obj.location.x = x * math.cos(ANGLE) - y * math.sin(ANGLE)
    obj.location.y = x * math.sin(ANGLE) + y * math.cos(ANGLE)
    obj.rotation_euler.z += ANGLE
    return place(obj, group, color)


def box(name, dimensions, location):
    bpy.ops.mesh.primitive_cube_add(size=1, location=location)
    obj = bpy.context.object
    obj.name = name
    obj.scale = dimensions
    return obj


def make_hardware(group):
    glass_bottom = GLASS_TOP - GLASS_THICKNESS
    glass = CASE['radial_mesh']('Vidro frontal', [(glass_bottom, GLASS_DIAMETER / 2),
                              (GLASS_TOP - 0.12, GLASS_DIAMETER / 2),
                              (GLASS_TOP, GLASS_DIAMETER / 2 - 0.12)])
    lcd = CASE['cylinder']('LCD e toque', LCD_DIAMETER, PCB_TOP + 0.12,
                           glass_bottom, segments=128)
    pcb = CASE['cylinder']('Placa circular', 35.0, PCB_BOTTOM, PCB_TOP, segments=128)
    tab = box('Prolongamento USB da PCB', (14.23, 4.05, PCB_TOP - PCB_BOTTOM),
              (-0.2, -17.15, (PCB_TOP + PCB_BOTTOM) / 2))
    CASE['boolean'](pcb, tab, 'UNION')
    active = CASE['cylinder']('Área ativa Ø32,4', ACTIVE_DIAMETER, GLASS_TOP,
                              GLASS_TOP + 0.025, segments=128)
    board_part(glass, group, (0.12, 0.22, 0.29))
    board_part(active, group, (0.036, 0.067, 0.088))
    board_part(lcd, group, (0.48, 0.53, 0.57))
    board_part(pcb, group, (0.71, 0.47, 0.11))

    usb = box('USB-C | receptáculo', USB_BODY, (USB_X, USB_FACE + USB_BODY[1] / 2, USB_Z))
    socket = box('Boca USB-C', (8.2, 3.1, 2.45), (USB_X, USB_FACE + 1.25, USB_Z))
    CASE['boolean'](usb, socket)
    board_part(usb, group, (0.59, 0.63, 0.65))

    rear_parts = [
        ('Módulo ESP32-C3', (13.2, 12.5, 2.4), (0, 10.3), (0.52, 0.57, 0.60)),
        ('Botão RESET', (3.2, 4.1, 2.1), (10.7, 9.0), (0.57, 0.62, 0.64)),
        ('Botão BOOT', (3.2, 4.1, 2.1), (-11.5, 9.1), (0.57, 0.62, 0.64)),
        ('Conector BAT', (5.2, 4.1, 2.7), (-11.0, -7.0), (0.86, 0.84, 0.75)),
        ('Conector UART', (5.8, 4.2, 2.4), (10.8, -8.3), (0.86, 0.84, 0.75)),
        ('Conector do flex', (4.4, 5.4, 1.6), (3.5, -11.5), (0.18, 0.16, 0.13)),
        ('Controlador de alimentação', (5.4, 4.1, 1.1), (-11.4, 1.0), (0.12, 0.13, 0.14)),
        ('Botão de energia', (2.8, 5.1, 1.9), (POWER_FACE + 1.4, POWER_Y), (0.47, 0.50, 0.54)),
    ]
    for name, dimensions, (x, y), color in rear_parts:
        obj = box(name, dimensions, (x, y, PCB_BOTTOM - dimensions[2] / 2))
        board_part(obj, group, color)
    return glass, active, lcd, pcb, usb


def make_gauges(group):
    plug = box('Trajeto de entrada USB-C', (8.4, 12.0, 2.45),
               (USB_X, USB_FACE - 5.0, USB_Z))
    power = box('Acesso ao botão de energia', (11.0, 3.0, 2.0),
                (POWER_FACE - 4.5, POWER_Y, POWER_Z))
    return [board_part(obj, group, (0.88, 0.20, 0.12)) for obj in (plug, power)]


def interference(target, obj):
    duplicate = target.copy()
    duplicate.data = target.data.copy()
    clip = obj.copy()
    clip.data = obj.data.copy()
    bpy.context.scene.collection.objects.link(duplicate)
    bpy.context.scene.collection.objects.link(clip)
    CASE['boolean'](duplicate, clip, 'INTERSECT')
    mesh = duplicate.data
    mesh.calc_loop_triangles()
    volume = 0.0
    for triangle in mesh.loop_triangles:
        a, b, c = (mesh.vertices[index].co for index in triangle.vertices)
        volume += a.dot(b.cross(c)) / 6
    bpy.data.objects.remove(duplicate, do_unlink=True)
    return abs(volume * target.matrix_world.to_3x3().determinant())


def check_assembly(body, back, hardware, gauges, battery, insertion_parts):
    tolerance = 0.005  # mm³, below the mesh precision relevant to fit.
    groups = [('Corpo', body, [*hardware, *gauges, battery]),
              ('Tampa', back, [*hardware, battery]), ('Bateria', battery, hardware)]
    for name, target, objects in groups:
        for obj in objects:
            volume = interference(target, obj)
            if volume > tolerance:
                print(f'{name} × {obj.name}: {volume:.3f} mm³', flush=True)
                assert V1, f'Interferência na montagem v2: {name} × {obj.name}'
    if V1:
        return

    # Sample rear insertion with the cover and battery removed.
    for obj in insertion_parts:
        original_z = obj.location.z
        for step in range(1, 23):
            obj.location.z = original_z - step * 0.5
            assert interference(body, obj) <= tolerance, (obj.name, step * 0.5)
        obj.location.z = original_z
    bpy.context.view_layer.update()
    print('V2: montagem, gabaritos de acesso e 22 posições de inserção por peça verificados.')


def setup_camera():
    scene = bpy.context.scene
    scene.unit_settings.system = 'METRIC'
    scene.unit_settings.scale_length = 0.001
    scene.unit_settings.length_unit = 'MILLIMETERS'
    bpy.ops.object.camera_add(location=(77, -83, 65))
    camera = bpy.context.object
    camera.data.type = 'ORTHO'
    camera.data.ortho_scale = 70
    camera.rotation_euler = (-camera.location).to_track_quat('-Z', 'Y').to_euler()
    scene.camera = camera
    scene.render.engine = 'BLENDER_WORKBENCH'
    shading = scene.display.shading
    shading.light = 'STUDIO'
    shading.color_type = 'OBJECT'
    shading.show_cavity = True
    shading.cavity_type = 'BOTH'
    shading.background_type = 'WORLD'
    scene.world.color = (0.36, 0.39, 0.41)
    scene.render.resolution_x = 1120
    scene.render.resolution_y = 1000
    scene.render.resolution_percentage = 100
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type == 'VIEW_3D':
                area.spaces.active.shading.color_type = 'OBJECT'
                view = area.spaces.active.region_3d
                view.view_rotation = camera.rotation_euler.to_quaternion()
                view.view_location = (0, 0, 3)
                view.view_distance = 83
    return camera


def main():
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.object.delete(use_global=False)
    version = 'v1' if V1 else 'v2'
    enclosure = collection(f'Caixa {version}')
    hardware = collection('Módulo C3 | dimensões preliminares')
    access = collection('Gabaritos de acesso | ligar para inspecionar')
    power = collection('Bateria 302030 | volume nominal')
    if V1:
        body, back = CASE['make_body'](), CASE['make_back']()
    else:
        ports = [('USB-C', 12.4, 5.1, USB_Z, 0, USB_X),
                 ('Liga/desliga', 7.0, 4.2, POWER_Z, -90, -POWER_Y)]
        body = CASE['make_body'](SEAT_Z, CASE['CASE_RADIUS'] + 0.4, ports,
                                 rear_keyway=(20.85, 24, PCB_TOP + 0.35))
        back = CASE['make_back'](CASE['BACK_DIAMETER'] + 0.8)
    place(body, enclosure, (0.15, 0.23, 0.20))
    place(back, enclosure, (0.24, 0.33, 0.29))
    glass, active, lcd, pcb, usb = make_hardware(hardware)
    gauges = make_gauges(access)
    battery = place(box('Bateria 30 × 20 × 3', (20, 30, 3), (0, 0, 1.7)),
                    power, (0.66, 0.71, 0.75))
    check_assembly(body, back, list(hardware.objects), gauges, battery, (glass, lcd, pcb, usb))
    if not V1:
        CASE['validate_and_export'](body, 'corpo-v2.stl')
        CASE['validate_and_export'](back, 'tampa-v2.stl')
    access.hide_render = True
    access.hide_viewport = True
    camera = setup_camera()
    bpy.ops.object.select_all(action='DESELECT')
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(OUTPUT / f'montagem-c3-{version}.blend'), compress=True)

    # Exploded rear view, generated after saving the assembled inspection file.
    body.location.z += 23
    glass.location.z += 14
    active.location.z += 14
    lcd.location.z += 6
    back.location.z -= 17
    battery.location.z -= 15
    camera.location = (81, -95, -77)
    camera.rotation_euler = (Vector((0, 0, 8)) - camera.location).to_track_quat('-Z', 'Y').to_euler()
    camera.data.ortho_scale = 90
    image = 'montagem-c3-explodida.png' if V1 else 'montagem-c3-v2-explodida.png'
    bpy.context.scene.render.filepath = str(OUTPUT / image)
    bpy.ops.render.render(write_still=True)


if __name__ == '__main__':
    main()
