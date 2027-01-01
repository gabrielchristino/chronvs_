"""Caixa compacta para a ESP32-2424S012C com bateria fina e pulseira de pinos.

Gere o STL e as imagens a partir da raiz do repositório:

    blender --background --factory-startup --python-exit-code 1 \
        --python body/compacta-2424s012c/compacta.py -- --preview

Medidas em milímetros. Vista pelo vidro: 12h em +Y, USB-C às 3h (+X).
Z = 0 é o fundo, que encosta no pulso. As funções de geometria e as janelas
do USB-C e do interruptor, já testadas na impressão, vêm de berco.py.
"""

import importlib.util
import math
from pathlib import Path
import sys

import bpy
from mathutils import Vector

HERE = Path(__file__).resolve().parent
_spec = importlib.util.spec_from_file_location(
    'berco', HERE.parent / 'berco-2424s012c' / 'berco.py')
B = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(B)
B.OUTPUT_DIR = HERE

# --- Conjunto ---------------------------------------------------------------
STACK = 10.0            # Da frente do vidro ao verso da bateria (medido pelo usuário).
STACK_CLEAR = 0.3       # Folga sob a bateria: fios, fita e variação da célula.
GLASS_T = B.GLASS_T
GLASS_D = B.GLASS_TOP_D
BOARD_T = B.BOARD_T

# --- Caixa ------------------------------------------------------------------
FLOOR = 0.8
RIM = 0.84              # Aro em volta do vidro: duas linhas de 0,42 mm.
R_BORE = B.R_BORE       # Furo da placa.
R_GLASS = GLASS_D / 2 + B.GLASS_TOP_CLEAR
R_OUT = R_GLASS + RIM
BOTTOM_CHAMFER = 2.2    # Fundo estreito: a caixa parece mais fina no pulso.
INNER_CHAMFER = 1.0
TOP_ROUND = 0.4
TOP_Z = FLOOR + STACK_CLEAR + STACK
SHOULDER_Z = TOP_Z - GLASS_T        # Degrau onde o vidro apoia e é colado.
BOARD_BACK = SHOULDER_Z - BOARD_T
USB_WALL = B.USB_OUTER_WALL
RELIEF_Z = BOTTOM_CHAMFER + 0.1

# --- Alças ------------------------------------------------------------------
STRAP_W = 20.0          # Pulseira do Amazfit GTS 4 Mini, com pino de engate rápido.
LUG_GAP = STRAP_W + 0.4
LUG_T = 3.2
PIN_Y, PIN_Z = 22.0, 2.0  # A 23,6 mm as alças davam 51,2 mm: grande no pulso.
LUG_R = 1.7             # Raio da ponta em volta do pino.
STRAP_END_R = 1.75      # Ponta da pulseira de até 3,5 mm.
STRAP_CLEAR = 0.45
POCKET_WALL = 0.84      # Parede que sobra atrás da ponta da pulseira: duas linhas.
PAD_TOP = 4.4           # Topo do reforço interno, abaixo da placa.
PIN_BORE, PIN_DEPTH = 1.25, 1.4

# --- Variante passante (--passante) -----------------------------------------
# Pulseira de tecido que passa por baixo da caixa e sobe por um rasgo de cada
# lado, entre a parede e uma barra fixa. Sem pinos.
PASSANTE = '--passante' in sys.argv
BAND_W = 25.0
BAND_GAP = BAND_W + 0.8
BAND_SLOT = 1.8         # Passagem livre em volta da barra (tecido de até ~1,6 mm).
BAR_W, BAR_H = 2.6, 2.2
BAR_R = 1.0             # Raio da barra, onde o tecido dobra.
POST_T = 3.0            # Colunas nas pontas da barra.
ROOF_K = 16.5           # Teto do rasgo a 45°: y = z + ROOF_K. Livra o interruptor.
BAR_CY = ROOF_K + BAR_H - BAR_R + (BAR_R + BAND_SLOT) * math.sqrt(2)
SLOT_Y = BAR_CY - BAR_R - BAND_SLOT     # Parede de dentro do rasgo.
BAR_OUT = BAR_CY - BAR_R + BAR_W


def x_cylinder(name, radius, x0, x1, y, z, segments=48):
    pts = [(y + radius * math.cos(i * math.tau / segments),
            z + radius * math.sin(i * math.tau / segments)) for i in range(segments)]
    return B.prism(name, pts, x0, x1)


def lug(sx, sy):
    """Alça curta: perfil lateral cruzado com a planta de canto arredondado."""
    side = [(14.0, 0.0)]
    d = LUG_R / math.sqrt(2)
    side.append((PIN_Y + d - (PIN_Z - d), 0.0))   # 45° a partir da mesa.
    for i in range(13):
        a = math.radians(-45 + i * 105 / 12)
        side.append((PIN_Y + LUG_R * math.cos(a), PIN_Z + LUG_R * math.sin(a)))
    side += [(20.0, 6.4), (14.0, 6.4)]
    x0 = LUG_GAP / 2
    x1 = x0 + LUG_T
    tip = PIN_Y + LUG_R + 0.1
    r = 1.4
    # A raiz fecha para dentro do fundo chanfrado, sem quina solta na mesa.
    inside = R_OUT - BOTTOM_CHAMFER - 0.05        # Contorno do fundo, na mesa.
    root = x1 - 1.5
    plan = [(x0, 14.0), (root, math.sqrt(inside ** 2 - root ** 2)),
            (x1, math.sqrt((R_OUT + 0.6) ** 2 - x1 ** 2)), (x1, tip - r)]
    plan += [(x1 - r + r * math.cos(a), tip - r + r * math.sin(a))
             for a in (math.radians(i * 90 / 8) for i in range(1, 9))]
    plan += [(x0, tip)]
    lo, hi = sorted((sx * (x0 - 1), sx * (x1 + 3)))
    solid = B.prism('Alça', [(sy * y, z) for y, z in side], lo, hi)
    B.boolean(solid, B.prism('Planta', [(sx * x, sy * y) for x, y in plan], -1, 9, axis='z'),
              'INTERSECT')
    return solid


def post(sx, sy):
    """Coluna que liga a ponta da barra ao corpo."""
    x0 = BAND_GAP / 2
    x1 = x0 + POST_T
    side = [(12.0, 0.0), (BAR_OUT - 0.4, 0.0), (BAR_OUT, 0.4), (BAR_OUT, BAR_H - 0.6),
            (BAR_OUT - 0.6, BAR_H), (19.0, 5.2), (12.0, 5.2)]
    inside = R_OUT - BOTTOM_CHAMFER - 0.05
    root, c = x1 - 1.5, 1.8
    plan = [(x0, 13.0), (root, math.sqrt(inside ** 2 - root ** 2)),
            (x1, math.sqrt((R_OUT + 0.6) ** 2 - x1 ** 2)), (x1, BAR_OUT + 0.1 - c)]
    plan += [(x1 - c + c * math.cos(a), BAR_OUT + 0.1 - c + c * math.sin(a))
             for a in (math.radians(i * 90 / 8) for i in range(1, 9))]
    plan += [(x0, BAR_OUT + 0.1)]
    lo, hi = sorted((sx * (x0 - 1), sx * (x1 + 1)))
    solid = B.prism('Coluna', [(sy * y, z) for y, z in side], lo, hi)
    B.boolean(solid, B.prism('Planta', [(sx * x, sy * y) for x, y in plan], -1, 9, axis='z'),
              'INTERSECT')
    return solid


def band_slot(case, sy):
    """Reforço interno e rasgo aberto; a barra entra depois."""
    back = SLOT_Y - POCKET_WALL
    k = ROOF_K - POCKET_WALL * math.sqrt(2)     # Mesma parede ao longo do teto a 45°.
    pad = B.cylinder('Reforço', 2 * R_BORE + 0.6, FLOOR - 0.2, 6.0, segments=140)
    keep = [(back, 0.0), (back, back - k), (k + 6.5, 6.5), (30, 6.5), (30, 0.0)]
    B.boolean(pad, B.prism('Limite do reforço', [(sy * y, z) for y, z in keep], -9, 9), 'INTERSECT')
    # Acima do cruzamento com o furo, o reforço some dentro da parede.
    B.boolean(case, pad, 'UNION')
    far = 30.0
    cut = [(SLOT_Y - 1.6, -1.0), (SLOT_Y, 0.6), (SLOT_Y, SLOT_Y - ROOF_K),
           (far, far - ROOF_K), (far, -1.0)]
    B.boolean(case, B.prism('Rasgo', [(sy * y, z) for y, z in cut],
                            -BAND_GAP / 2, BAND_GAP / 2))


def bar(sy):
    """Barra de topo arredondado, impressa direto na mesa."""
    y0, y1, e = BAR_CY - BAR_R, BAR_OUT, 0.4
    pts = [(y0 + e, 0.0), (y1 - e, 0.0), (y1, e)]
    pts += [(y1 - BAR_R + BAR_R * math.cos(a), BAR_H - BAR_R + BAR_R * math.sin(a))
            for a in (math.radians(i * 90 / 10) for i in range(11))]
    pts += [(BAR_CY + BAR_R * math.cos(a), BAR_H - BAR_R + BAR_R * math.sin(a))
            for a in (math.radians(90 + i * 90 / 10) for i in range(11))]
    pts += [(y0, e)]
    half = BAND_GAP / 2 + 0.7
    return B.prism('Barra', [(sy * y, z) for y, z in pts], -half, half)


def make_case(bars=True):
    outer = [(0.0, R_OUT - BOTTOM_CHAMFER), (BOTTOM_CHAMFER, R_OUT)]
    outer += [(TOP_Z - TOP_ROUND + TOP_ROUND * math.sin(a), R_OUT - TOP_ROUND + TOP_ROUND * math.cos(a))
              for a in (i * math.pi / 16 for i in range(9))]
    case = B.revolve('Caixa', outer)
    for sx in (-1, 1):
        for sy in (-1, 1):
            B.boolean(case, (post if PASSANTE else lug)(sx, sy), 'UNION')
    B.boolean(case, B.revolve('Interior', [
        (FLOOR, R_BORE - INNER_CHAMFER), (FLOOR + INNER_CHAMFER, R_BORE),
        (TOP_Z + 1, R_BORE)], segments=160))
    B.boolean(case, B.revolve('Encaixe do vidro', [
        (SHOULDER_Z, R_GLASS), (TOP_Z + 1, R_GLASS)], segments=150))
    # Reforço plano por dentro, às 12h e às 6h, atrás da ponta da pulseira.
    pad_y = PIN_Y - STRAP_END_R - STRAP_CLEAR - POCKET_WALL
    for sy in () if PASSANTE else (-1, 1):
        pad = B.cylinder('Reforço', 2 * R_BORE + 0.6, FLOOR - 0.2, PAD_TOP, segments=140)
        B.boolean(pad, B.prism('Limite do reforço', [(-9, sy * pad_y), (9, sy * pad_y),
                                                   (9, sy * 30), (-9, sy * 30)], 0, 9, axis='z'),
                  'INTERSECT')
        B.boolean(case, pad, 'UNION')
    # Alívio interno do USB-C, aberto até o degrau, como na caixa aprovada.
    half, rg = math.radians(B.USB_GAP_DEG / 2), R_OUT - USB_WALL
    wedge = [(0.0, 0.0)] + [(rg * math.cos(-half + 2 * half * k / 24),
                             rg * math.sin(-half + 2 * half * k / 24)) for k in range(25)]
    B.boolean(case, B.prism('Vão do USB-C', wedge, RELIEF_Z, SHOULDER_Z + 0.01, axis='z'))
    usb_z = BOARD_BACK - B.USB_TOP_GAP - B.USB_H / 2
    B.boolean(case, B.radial_slot('USB-C', B.USB_W, B.USB_H, R_BORE - 1, R_OUT + 3, 0,
                                  usb_z, radius=B.USB_ROUND))
    pocket = B.radial_slot('Rebaixo', B.USB_PLUG_W, B.USB_PLUG_H, R_BORE, R_OUT + 3, 0,
                           usb_z, radius=B.USB_PLUG_H / 2)
    rp = R_OUT - B.USB_PLUG_DEPTH
    B.boolean(pocket, B.revolve('Fundo do rebaixo', [(-2, rp), (TOP_Z + 2, rp)]))
    B.boolean(case, pocket)
    sw_z = BOARD_BACK - B.SWITCH_T / 2 + B.SWITCH_RAISE
    B.boolean(case, B.radial_slot('Interruptor', B.SWITCH_W, B.SWITCH_H, R_BORE - 0.5,
                                  R_OUT + 1, -B.SWITCH_FROM_USB, sw_z, radius=1.0))
    for sy in (-1, 1) if PASSANTE else ():
        band_slot(case, sy)
        if bars:
            B.boolean(case, bar(sy), 'UNION')
    for sy in () if PASSANTE else (-1, 1):
        # Rebaixo na parede para a ponta da pulseira: encurta as alças.
        # O teto sobe a 45° para fora e imprime sem suporte.
        r = STRAP_END_R + STRAP_CLEAR
        arc = [(PIN_Y + r * math.cos(a), PIN_Z + r * math.sin(a))
               for a in (math.radians(135 + i * 135 / 24) for i in range(25))]
        far = PIN_Y + 4
        arc += [(far, PIN_Z - r), (far, arc[0][1] + far - arc[0][0])]
        B.boolean(case, B.prism('Folga da pulseira', [(sy * y, z) for y, z in arc],
                                -LUG_GAP / 2, LUG_GAP / 2))
        reach = LUG_GAP / 2 + PIN_DEPTH
        B.boolean(case, x_cylinder('Furos do pino', PIN_BORE / 2, -reach, reach,
                                   sy * PIN_Y, PIN_Z, segments=24))
    return case


def hardware():
    """Volumes medidos; o da bateria é só a altura que sobra sob a placa."""
    board = B.cylinder('Placa', B.BODY_D, BOARD_BACK, SHOULDER_Z, segments=96)
    glass = B.cylinder('Vidro', GLASS_D, SHOULDER_Z + 0.01, TOP_Z, segments=96)
    usb = B.prism('USB-C corpo', B.rounded_rect(7.0, 8.9, 0.3, 19.25 - 3.5, 0),
                  BOARD_BACK - B.USB_T, BOARD_BACK - 0.01, axis='z')
    battery = B.prism('Bateria', B.rounded_rect(20, 30, 1.0), FLOOR + STACK_CLEAR,
                      FLOOR + STACK_CLEAR + 3.0, axis='z')
    # Corpo do interruptor: altura medida, posição estimada por foto.
    switch = B.prism('Interruptor corpo', [(-2.55, 15.4), (2.55, 15.4), (2.55, 18.2), (-2.55, 18.2)],
                     BOARD_BACK - B.SWITCH_T, BOARD_BACK - 0.01, -B.SWITCH_FROM_USB, axis='z')
    straps = [x_cylinder('Ponta da pulseira', STRAP_END_R, -STRAP_W / 2, STRAP_W / 2,
                         sy * PIN_Y, PIN_Z) for sy in (-1, 1)]
    if PASSANTE:
        for obj in straps:
            bpy.data.objects.remove(obj, do_unlink=True)
        # Tecido de 1,5 mm: por baixo da caixa, sobe no rasgo e passa pela barra.
        t, g = 1.5, 0.12
        ri, zc = BAR_R + g, BAR_H - BAR_R
        yo = BAR_OUT - BAR_R
        path = lambda q: ([(BAR_CY + q * math.cos(a), zc + q * math.sin(a))
                           for a in (math.radians(180 - i * 9) for i in range(11))]
                          + [(yo + q * math.cos(a), zc + q * math.sin(a))
                             for a in (math.radians(90 - i * 9) for i in range(11))])
        straps = []
        for sy in (-1, 1):
            pts = [(BAR_CY - ri, -0.1)] + path(ri) + [(yo + ri, -6.0), (yo + ri + t, -6.0)]
            pts += path(ri + t)[::-1] + [(BAR_CY - ri - t, -0.1)]
            straps.append(B.prism('Pulseira', [(sy * y, z) for y, z in pts], -BAND_W / 2, BAND_W / 2))
        under = BAR_CY - ri
        straps.append(B.prism('Pulseira embaixo', [(-under, -0.1 - t), (under, -0.1 - t),
                                                    (under, -0.1), (-under, -0.1)],
                              -BAND_W / 2, BAND_W / 2))
    return board, glass, usb, switch, battery, straps


def overlap(a, b):
    copy, tool = a.copy(), b.copy()
    copy.data, tool.data = a.data.copy(), b.data.copy()
    for obj in (copy, tool):
        bpy.context.collection.objects.link(obj)
    B.boolean(copy, tool, 'INTERSECT')
    copy.data.calc_loop_triangles()
    v = copy.data.vertices
    volume = sum(v[t.vertices[0]].co.dot(v[t.vertices[1]].co.cross(v[t.vertices[2]].co))
                 for t in copy.data.loop_triangles) / 6
    bpy.data.objects.remove(copy, do_unlink=True)
    return abs(volume)


def check(case, parts):
    board, glass, usb, switch, battery, straps = parts
    # Controle: a mesma conta tem de acusar uma peça que invade a parede.
    probe = B.cylinder('Controle', 2 * R_OUT, 4, 5, segments=96)
    assert overlap(case, probe) > 10, 'a checagem de interferência não funciona'
    bpy.data.objects.remove(probe, do_unlink=True)
    for part in (board, glass, usb, switch, battery, *straps):
        lifts = (0,) if part in straps else (0, 0.5, 1, 2, 4, 6, 8, 10)
        for dz in lifts:                       # Entrada por cima.
            for vert in part.data.vertices:
                vert.co.z += dz
            volume = overlap(case, part)
            for vert in part.data.vertices:
                vert.co.z -= dz
            assert volume < 0.005, f'{part.name} a +{dz} mm invade {volume:.3f} mm³'
    if PASSANTE:
        # Passagem livre: um cilindro de BAND_SLOT - 0,05 em volta da barra.
        open_case = make_case(bars=False)
        for sy in (-1, 1):
            free = x_cylinder('Passagem', BAR_R + BAND_SLOT - 0.05, -BAND_W / 2, BAND_W / 2,
                              sy * BAR_CY, BAR_H - BAR_R)
            assert overlap(open_case, free) < 0.005, 'rasgo mais estreito que BAND_SLOT'
            bpy.data.objects.remove(free, do_unlink=True)
        bpy.data.objects.remove(open_case, do_unlink=True)
        print(f'Rasgo livre de {BAND_SLOT:.1f} mm em volta da barra')
    for sy in (-1, 1):
        for z in (1.0, 2.0, 3.0, 4.0):
            hit, a, *_ = case.ray_cast(Vector((0, 0, z)), Vector((0, sy, 0)))
            # Segundo toque a partir de dentro: a face de fora da parede.
            _, b, *_ = case.ray_cast(a + Vector((0, sy * 0.01, 0)), Vector((0, sy, 0)))
            wall = abs(b.y) - abs(a.y)
            print(f'Parede atrás da pulseira, y {sy * abs(a.y):.2f}, z {z}: {wall:.2f} mm')
            assert hit and wall > 0.8
    print('Encaixe: placa, vidro, USB-C, interruptor, bateria e pulseira sem interferência.')


def shot(name, position, scale, target=(0, 0, 5)):
    scene = bpy.context.scene
    camera = scene.camera
    camera.location = position
    camera.rotation_euler = (Vector(target) - Vector(position)).to_track_quat('-Z', 'Y').to_euler()
    camera.data.ortho_scale = scale
    scene.render.filepath = str(HERE / (name.replace('preview-', 'preview-passante-') if PASSANTE else name))
    bpy.ops.render.render(write_still=True)


def preview(case, parts):
    board, glass, usb, switch, battery, straps = parts
    switch.color = (0.6, 0.63, 0.65, 1)
    case.color = (0.10, 0.20, 0.17, 1)
    glass.color = (0.03, 0.05, 0.05, 1)
    board.color = (0.45, 0.32, 0.10, 1)
    usb.color = (0.6, 0.63, 0.65, 1)
    battery.color = (0.8, 0.8, 0.78, 1)
    for s in straps:
        s.color = (0.35, 0.36, 0.36, 1)
    bpy.ops.object.camera_add()
    scene = bpy.context.scene
    scene.camera = bpy.context.object
    scene.camera.data.type = 'ORTHO'
    scene.render.engine = 'BLENDER_WORKBENCH'
    shading = scene.display.shading
    shading.light, shading.color_type = 'STUDIO', 'OBJECT'
    shading.show_cavity, shading.cavity_type = True, 'BOTH'
    shading.background_type = 'WORLD'
    if scene.world is None:
        scene.world = bpy.data.worlds.new('Fundo')
    scene.world.color = (0.36, 0.39, 0.38)
    scene.render.resolution_x, scene.render.resolution_y = 1000, 800
    shot('preview-montada.png', (70, -80, 65), 66)
    shot('preview-lateral.png', (120, 0, 5.5), 62)
    shot('preview-fundo.png', (60, -70, -75), 66)
    for obj, dz in ((glass, 30), (board, 22), (usb, 22), (switch, 22), (battery, 12)):
        obj.location.z = dz
    shot('preview-explodida.png', (70, -80, 65), 82, (0, 0, 16))


def main():
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.object.delete(use_global=False)
    case = make_case()
    B.validate_and_export(case, 'caixa-passante.stl' if PASSANTE else 'caixa-compacta.stl')
    tip = BAR_OUT if PASSANTE else PIN_Y + LUG_R
    print(f'Corpo Ø {2 * R_OUT:.2f} × {TOP_Z:.2f} mm; ponta a ponta {2 * tip:.1f} mm')
    parts = hardware()
    check(case, parts)
    if '--preview' in sys.argv:
        preview(case, parts)


if __name__ == '__main__':
    main()
