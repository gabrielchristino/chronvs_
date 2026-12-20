"""Berço de pulso para a ESP32-2424S012C na carcaça preta de fábrica.

Gere os STLs com o Blender em segundo plano, a partir da raiz do repositório:

    blender --background --factory-startup --python-exit-code 1 \
        --python body/berco-2424s012c/berco.py -- --preview

Todas as medidas estão em milímetros. Vista de cima (pelo vidro): 12h em +Y,
3h em +X, ângulos anti-horários a partir das 3h. Z = 0 é a face de baixo do
berço, que encosta no pulso.
"""

import math
from pathlib import Path
import struct
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

OUTPUT_DIR = Path(__file__).resolve().parent

# --- Carcaça preta de fábrica (medir com paquímetro e ajustar) -------------
BODY_D = 45.0           # Diâmetro externo da carcaça (medido).
BODY_H = 11.0           # Altura da carcaça, do fundo ao topo do aro (medida).
BODY_BOTTOM_ROUND = 1.2  # Arredondamento da borda inferior da carcaça.

# --- Ajuste do encaixe ------------------------------------------------------
CLEARANCE = 0.20        # Folga radial entre carcaça e parede.
WALL_COVER = 8.0        # Altura da parede sobre a carcaça: cobre o furo lateral e deixa 3 mm para puxar.
RIB_COUNT = 12          # Posições de nervura; as duas junto ao USB-C são omitidas.
RIB_D = 1.0
RIB_INTERFERENCE = 0.10  # Quanto cada nervura aperta a carcaça além da folga.
RIB_HEIGHT = 5.5        # Altura das nervuras a partir do degrau (aperto aprovado no teste).
WALL = 1.2              # Espessura da parede lateral.

# --- Bateria (501230: 5 × 12 × 30 mm nominal; medida com fita ~6 × 13 × 33) -
FLOOR = 1.0             # Espessura do fundo sob a bateria.
BAY_H = 5.6             # Altura livre: célula de 5,0 mm + 0,6 (sem a fita grossa).
LEDGE_W = 2.0           # Largura do degrau onde a carcaça apoia.

# --- Aberturas laterais -----------------------------------------------------
USB_ANGLE = 0           # USB-C às 3h.
# Abertura da carcaça medida: 11 × 4,5 mm, começando 2 mm acima do fundo.
# A janela do berço sobra 0,75–1 mm por lado para a capa do plugue passar.
USB_W, USB_H = 12.5, 6.5
USB_Z = 2.0 + 4.5 / 2   # Centro do USB-C medido a partir do fundo da carcaça.
BACK_BUTTON_HOLES = []  # Ex.: [(-10.0, -13.0)] para furos sob BOOT/RESET.

# --- Trilhos da pulseira (conector estilo Apple Watch) ---------------------
# As pontas da pulseira ficam por baixo da carcaça, às 12h e às 6h, ao lado
# da bateria, e entram deslizando pela lateral, de 3h ou de 9h. Nada sai do contorno redondo: de ponta a ponta mede o diâmetro.
LUG_ANGLES = (90, 270)
CONN_LEN = 31.0         # Largura da ponta da pulseira (medida: 31 mm).
# A ponta tem espessura uniforme (3–3,5 mm) e 5 mm de profundidade. O trilho é
# uma fenda justa, e três ressaltos no piso entram nas fendas pretas da ponta.
CH_INNER_H = 3.0        # Altura da fenda: a mais justa do teste (1 ponto) foi a aprovada.
CH_INNER_D = 5.2        # Profundidade: cobre toda a ponta de 5 mm.
CH_LEAD_IN = 0.4        # Chanfro de entrada na boca.
CH_FLOOR = 1.2          # Espessura sob a fenda (parte que encosta no pulso).
CH_ROOF = 1.2           # Espessura entre a fenda e o resto do berço.
MOUTH_Y = 17.0          # Fim da ponta da pulseira, a partir do centro; dali ela sai por baixo do aro.
BAY_WALL = 1.2          # Parede entre o compartimento da bateria e cada fenda.
BUMP_OFFSETS = (-7.5, 0.0, 7.5)  # Centros das fendas pretas, a partir do meio da ponta.
BUMP_FROM_TIP = 1.8     # Distância do fim da ponta até o centro das fendas.
BUMP_W, BUMP_L, BUMP_H = 1.0, 2.2, 0.45  # Largura, comprimento e altura de cada ressalto.

# --- Suporte desenhado no modelo -----------------------------------------
# Aletas finas dentro de cada fenda seguram o teto plano durante a impressão.
# Ficam SUP_GAP abaixo do teto (uma camada de ar): o teto é impresso como ponte
# e não gruda. Depois, quebre cada aleta no piso e puxe pela saída.
# Desligue o suporte automático do fatiador.
BUILTIN_SUPPORT = True
SUP_W = 0.6             # Espessura de cada aleta (uma linha com bico de 0,4 mm).
SUP_PITCH = 3.75        # Distância entre aletas; ficam a meio caminho dos ressaltos.
SUP_GAP = 0.2           # Ar entre a aleta e o teto: igual à altura de camada.
SUP_CLEAR = 0.4         # Distância da parede do fundo da fenda.

# --- Variante de estilo (berco-estilo.stl) --------------------------------
# Gerada à parte, com o mesmo encaixe. Cada recurso liga e desliga sozinho.
STYLE_TAPER_DEG = 10.0  # Lateral estreita para baixo (0 desliga); imprime sem suporte.
STYLE_KNURL = True      # Estrias verticais no alto do aro.
KNURL_COUNT = 60
KNURL_H = 3.0           # Altura da faixa serrilhada, a partir do topo.
KNURL_DEPTH = 0.35
STYLE_EXIT_ROUND = 0.8  # Arredonda o piso e chanfra a 45° o teto das saídas da pulseira (0 desliga).
STYLE_ENGRAVE = 'CHRONVS'  # Gravação no fundo, espelhada para ler por baixo ('' desliga).
ENGRAVE_SIZE = 6.5
ENGRAVE_DEPTH = 0.4

ESTILO = False          # Ligado pelo main() só para gerar a variante.

# --- Acabamento ------------------------------------------------------------
TOP_BEVEL = 0.5         # Bisel a 45° na borda superior.
USB_CHAMFER = 0.4       # Chanfro externo da janela do USB-C.

EPS = 0.02

# Derivadas
R_BORE = BODY_D / 2 + CLEARANCE
R_OUT = R_BORE + WALL
R_BAY = R_BORE - LEDGE_W
LEDGE_Z = FLOOR + BAY_H
BODY_TOP = LEDGE_Z + BODY_H
TOP_Z = LEDGE_Z + WALL_COVER
CH_Z = CH_FLOOR + CH_INNER_H / 2
CH_FRONT = MOUTH_Y
CH_BACK = CH_FRONT - CH_INNER_D
MOUTH_TOP = CH_Z + CH_INNER_H / 2 + CH_ROOF
BAY_HALF = CH_BACK - BAY_WALL     # Meia largura do compartimento entre as fendas.
LUG_TOP = MOUTH_TOP               # Altura do bloco de teste dos trilhos.
# Arredondamento da base, como (altura, recuo radial).
# Nenhum trecho passa de 45°, para a borda imprimir sem suporte.
BOTTOM_EDGE = [(0.0, -0.9), (0.55, -0.45), (1.15, -0.13), (1.8, 0.0)]


# --- Geometria básica -------------------------------------------------------
def new_object(name, vertices, faces):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    return obj


def revolve(name, rings, segments=192):
    """Sólido de revolução a partir de anéis (z, raio) em z não decrescente."""
    vertices = []
    for z, radius in rings:
        for i in range(segments):
            a = i * math.tau / segments
            vertices.append((radius * math.cos(a), radius * math.sin(a), z))
    faces = [tuple(range(segments))]
    for ring in range(len(rings) - 1):
        lo, hi = ring * segments, (ring + 1) * segments
        for i in range(segments):
            j = (i + 1) % segments
            faces.append((lo + i, lo + j, hi + j, hi + i))
    faces.append(tuple(range(len(vertices) - segments, len(vertices))))
    return new_object(name, vertices, faces)


def prism(name, profile, start, end, angle=90, axis='x'):
    """Extruda um perfil.

    axis='x': perfil (y, z), extrudado em x e girado para o ângulo dado
    (perfil +Y aponta para o ângulo).
    axis='z': perfil (x, y), extrudado em z de start a end.
    """
    rot = math.radians(angle - 90)
    c, s = math.cos(rot), math.sin(rot)
    vertices = []
    for depth in (start, end):
        for u, v in profile:
            if axis == 'x':
                x, y, z = depth, u, v
            else:
                x, y, z = u, v, depth
            vertices.append((x * c - y * s, x * s + y * c, z))
    n = len(profile)
    faces = [tuple(range(n)), tuple(range(n, 2 * n))]
    for i in range(n):
        j = (i + 1) % n
        faces.append((i, j, n + j, n + i))
    return new_object(name, vertices, faces)


def rounded_rect(width, height, radius, cx=0.0, cy=0.0, steps=8):
    radius = min(radius, width / 2 - EPS, height / 2 - EPS)
    pts = []
    for qx, qy, start in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
        ox = cx + qx * (width / 2 - radius)
        oy = cy + qy * (height / 2 - radius)
        for i in range(steps + 1):
            a = math.radians(start + i * 90 / steps)
            pts.append((ox + radius * math.cos(a), oy + radius * math.sin(a)))
    return pts


def cylinder(name, diameter, start, end, x=0.0, y=0.0, segments=48):
    pts = [(x + diameter / 2 * math.cos(i * math.tau / segments),
            y + diameter / 2 * math.sin(i * math.tau / segments)) for i in range(segments)]
    return prism(name, pts, start, end, axis='z')


def radial_slot(name, width, height, r0, r1, angle, z, radius=1.0, offset=0.0):
    pts = rounded_rect(width, height, radius, offset, z)
    rot = math.radians(angle - 90)
    c, s = math.cos(rot), math.sin(rot)
    vertices = [(x * c - y * s, x * s + y * c, zz)
                for y in (r0, r1) for x, zz in pts]
    n = len(pts)
    faces = [tuple(range(n)), tuple(range(n, 2 * n))]
    for i in range(n):
        j = (i + 1) % n
        faces.append((i, j, n + j, n + i))
    return new_object(name, vertices, faces)


def loft(name, layers):
    """Une contornos (z, pontos) com o mesmo número de pontos."""
    n = len(layers[0][1])
    vertices = [(x, y, z) for z, pts in layers for x, y in pts]
    faces = [tuple(reversed(range(n)))]
    for k in range(len(layers) - 1):
        lo, hi = k * n, (k + 1) * n
        for i in range(n):
            j = (i + 1) % n
            faces.append((lo + i, lo + j, hi + j, hi + i))
    faces.append(tuple(range(len(vertices) - n, len(vertices))))
    return new_object(name, vertices, faces)


def radial_frustum(name, w0, h0, w1, h1, r0, r1, angle, z, radius=1.0):
    """Janela radial que muda de tamanho entre os raios r0 e r1 (chanfro)."""
    rot = math.radians(angle - 90)
    c, s = math.cos(rot), math.sin(rot)
    vertices = []
    for w, h, y in ((w0, h0, r0), (w1, h1, r1)):
        for x, zz in rounded_rect(w, h, radius + (w - w0) / 2, 0, z):
            vertices.append((x * c - y * s, x * s + y * c, zz))
    n = len(vertices) // 2
    faces = [tuple(range(n)), tuple(range(n, 2 * n))]
    for i in range(n):
        j = (i + 1) % n
        faces.append((i, j, n + j, n + i))
    return new_object(name, vertices, faces)


def boolean(target, tool, operation='DIFFERENCE'):
    bpy.context.view_layer.objects.active = target
    modifier = target.modifiers.new(tool.name, 'BOOLEAN')
    modifier.operation = operation
    modifier.solver = 'EXACT'
    modifier.object = tool
    bpy.ops.object.modifier_apply(modifier=modifier.name)
    bpy.data.objects.remove(tool, do_unlink=True)


# --- Peças ------------------------------------------------------------------
def lug_block(angle, length=CONN_LEN, back=0.0):
    """Bloco reto com o trilho, usado só no teste dos trilhos."""
    f, t = CH_FRONT, LUG_TOP
    profile = [(back, 0), (f, 0), (f, t - 1.0), (f - 1.0, t), (back, t)]
    return prism('Bloco', profile, -length / 2, length / 2, angle)


def channel_cutter(angle, length=CONN_LEN, tolerance=0.0, exit_to=None):
    """Fenda justa para a ponta da pulseira, com chanfro na boca.

    O teto é plano para apertar a ponta e precisa de suporte ao imprimir.
    """
    h = CH_INNER_H / 2 + tolerance
    b, f, c, e = CH_BACK, CH_FRONT, CH_Z, CH_LEAD_IN
    x = (f + 2) if exit_to is None else exit_to
    if exit_to is not None:
        e = 0.0  # Entrada lateral: a fenda segue reta até sair por baixo do aro.
    profile = [
        (b, c - h), (f - e, c - h), (f, c - h - e), (x, c - h - e),
        (x, c + h + e), (f, c + h + e), (f - e, c + h), (b, c + h),
    ]
    return prism('Trilho', profile, -length / 2 - 0.25, length / 2 + 0.25, angle)


def bumps(angle, tolerance=0.0):
    """Ressaltos arredondados no piso: a ponta desliza de lado por cima deles."""
    floor = CH_Z - CH_INNER_H / 2 - tolerance
    r = CH_BACK + BUMP_FROM_TIP
    # Seção redonda de Ø BUMP_W, afundada no piso: não passa do fundo do berço.
    return [radial_slot('Trava', BUMP_W, BUMP_W, r - BUMP_L / 2, r + BUMP_L / 2,
                        angle, floor + BUMP_H - BUMP_W / 2, radius=BUMP_W / 2, offset=offset)
            for offset in BUMP_OFFSETS]


def support_fins(angle, y_end, half_len, tolerance=0.0, clip_r=None):
    """Aletas radiais destacáveis sob o teto da fenda, entre os ressaltos."""
    if not BUILTIN_SUPPORT:
        return []
    floor = CH_Z - CH_INNER_H / 2 - tolerance
    roof = CH_Z + CH_INNER_H / 2 + tolerance
    y0 = CH_BACK + SUP_CLEAR
    fins = []
    k = 0
    while True:
        x = SUP_PITCH / 2 + k * SUP_PITCH
        if x + SUP_W / 2 > half_len:
            break
        y1 = y_end
        if clip_r is not None:
            y1 = min(y1, math.sqrt(max(0.0, clip_r ** 2 - (abs(x) + SUP_W / 2) ** 2)))
        if y1 - y0 >= 2.0:
            for sx in (x, -x):
                rect = [(sx - SUP_W / 2, y0), (sx + SUP_W / 2, y0),
                        (sx + SUP_W / 2, y1), (sx - SUP_W / 2, y1)]
                fins.append(prism('Aleta', rect, floor - 0.05, roof - SUP_GAP, angle, axis='z'))
        k += 1
    return fins


def edge_offset(z):
    """Recuo do arredondamento da base na altura z."""
    if z >= BOTTOM_EDGE[-1][0]:
        return 0.0
    for (z0, d0), (z1, d1) in zip(BOTTOM_EDGE, BOTTOM_EDGE[1:]):
        if z <= z1:
            return d0 + (d1 - d0) * (max(z, z0) - z0) / (z1 - z0)
    return 0.0


TAPER_TOP = LEDGE_Z + BODY_BOTTOM_ROUND  # Acima daqui a parede fica reta.


def surface_r(z):
    """Raio da face externa na altura z, com a inclinação da variante."""
    taper = 0.0
    if ESTILO and STYLE_TAPER_DEG:
        taper = math.tan(math.radians(STYLE_TAPER_DEG)) * max(0.0, TAPER_TOP - z)
    return R_OUT + edge_offset(z) - taper


def knurl_cutter():
    """Anel com dentes para dentro: subtraído, deixa estrias arredondadas."""
    z0, z1 = TOP_Z - KNURL_H, TOP_Z + 1.0
    n = KNURL_COUNT * 24
    pts = []
    for i in range(n):
        a = i * math.tau / n
        f = max(0.0, math.cos(KNURL_COUNT * a))
        r = R_OUT + 0.05 - (KNURL_DEPTH + 0.05) * f
        pts.append((r * math.cos(a), r * math.sin(a)))
    ring = cylinder('Serrilha', 2 * R_OUT + 4, z0, z1, segments=192)
    boolean(ring, prism('Estrelas', pts, z0 - 1, z1 + 1, axis='z'))
    return ring


def exit_round_cutter(angle):
    """Arredonda o piso e chanfra o teto na saída da pulseira pela borda."""
    c = STYLE_EXIT_ROUND
    floor, roof = CH_Z - CH_INNER_H / 2, CH_Z + CH_INNER_H / 2
    big = R_OUT + 3
    rings = [(floor - c - 0.5, big), (floor - c, big)]
    for i in range(9):
        t = math.pi / 2 * i / 8
        z = floor - c + c * math.sin(t)
        # 0,1 mm para fora: o arco não termina tangente à face externa.
        rings.append((z, surface_r(z) - c + 0.1 + c * math.cos(t)))
    # O teto sobe 1,3 × c para ficar abaixo de 45° mesmo com a lateral inclinada.
    top = roof + 1.3 * c
    rings += [(roof, surface_r(roof) - c + 0.1), (top, surface_r(top) + 0.1),
              (top, big), (top + 0.5, big)]
    # Divisão diferente da do berço (192), para os vértices não coincidirem.
    tool = cylinder('Saída', 2 * big, floor - c - 0.5, top + 0.5, segments=96)
    boolean(tool, revolve('Saída interna', rings, segments=251))
    band = [(CH_BACK, floor - c - 1), (big + 1, floor - c - 1),
            (big + 1, top + 1), (CH_BACK, top + 1)]
    boolean(tool, prism('Faixa da saída', band, -big - 2, big + 2, angle), 'INTERSECT')
    return tool


def engraving():
    """Texto em baixo relevo no fundo, espelhado para ler com o relógio virado."""
    bpy.ops.object.text_add(location=(0, 0, (ENGRAVE_DEPTH - 1.0) / 2))
    text = bpy.context.object
    text.data.body = STYLE_ENGRAVE
    text.data.size = ENGRAVE_SIZE
    text.data.align_x = 'CENTER'
    text.data.align_y = 'CENTER'
    text.data.extrude = (ENGRAVE_DEPTH + 1.0) / 2
    text.data.resolution_u = 6
    text.scale.x = -1
    bpy.ops.object.select_all(action='DESELECT')
    text.select_set(True)
    bpy.context.view_layer.objects.active = text
    bpy.ops.object.convert(target='MESH')
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bm = bmesh.new()
    bm.from_mesh(text.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(text.data)
    bm.free()
    text.name = 'Gravação'
    return text


def battery_bay(bottom):
    """Compartimento da bateria: círculo sob a carcaça, cortado antes das fendas."""
    bay = cylinder('Compartimento', 2 * R_BAY, bottom, LEDGE_Z + 0.2, segments=192)
    clip = prism('Limite', rounded_rect(2 * R_BAY + 2, 2 * BAY_HALF, 0.5), bottom - 1,
                 LEDGE_Z + 1, axis='z')
    boolean(bay, clip, 'INTERSECT')
    return bay


def make_rib(angle):
    a = math.radians(angle)
    held = R_BORE + RIB_D / 2 - (CLEARANCE + RIB_INTERFERENCE)
    flush = R_BORE + RIB_D / 2
    layers = []
    # Pontas chanfradas: a de baixo imprime sem suporte, a de cima guia a carcaça.
    top = LEDGE_Z + min(RIB_HEIGHT, WALL_COVER)
    for z, r in ((LEDGE_Z + BODY_BOTTOM_ROUND, flush), (LEDGE_Z + BODY_BOTTOM_ROUND + 0.6, held),
                 (top - 1.2, held), (top - 0.4, flush)):
        pts = [(r * math.cos(a) + RIB_D / 2 * math.cos(i * math.tau / 20),
                r * math.sin(a) + RIB_D / 2 * math.sin(i * math.tau / 20)) for i in range(20)]
        layers.append((z, pts))
    return loft('Nervura', layers)


def make_cradle(with_lugs=True, with_floor=True):
    barrel = [(z, R_OUT + d) for z, d in BOTTOM_EDGE]
    if ESTILO and STYLE_TAPER_DEG:
        zs = [z for z, _ in BOTTOM_EDGE] + [TAPER_TOP]
        barrel = [(z, surface_r(z)) for z in zs]
    barrel += [(TOP_Z - TOP_BEVEL, R_OUT), (TOP_Z, R_OUT - TOP_BEVEL)]
    cradle = revolve('Berço', barrel)
    if ESTILO and STYLE_KNURL:
        boolean(cradle, knurl_cutter())
    boolean(cradle, battery_bay(FLOOR if with_floor else -1.0))
    inner = [
        (LEDGE_Z, R_BORE - BODY_BOTTOM_ROUND),
        (LEDGE_Z + BODY_BOTTOM_ROUND, R_BORE),
        (TOP_Z - 0.3, R_BORE),
        (TOP_Z, R_BORE + 0.3),                    # entrada chanfrada
        (TOP_Z + 1.0, R_BORE + 1.3),
    ]
    boolean(cradle, revolve('Interior', inner))
    for i in range(RIB_COUNT):
        offset = (i + 0.5) * 360 / RIB_COUNT
        if min(offset, 360 - offset) < 25:
            continue  # Sem nervura junto da janela do USB-C.
        boolean(cradle, make_rib(USB_ANGLE + offset), 'UNION')
    if with_lugs:
        for angle in LUG_ANGLES:
            # A fenda atravessa o berço de lado a lado: a ponta entra deslizando
            # pela lateral (3h ou 9h), como no conector do Apple Watch.
            boolean(cradle, channel_cutter(angle, length=2 * R_OUT + 4, exit_to=R_OUT + 2))
            for bump in bumps(angle):
                boolean(cradle, bump, 'UNION')
            # Aletas até a borda, para as paredes externas sobre a saída
            # também terem apoio; ficam 0,3 mm para dentro da superfície.
            for fin in support_fins(angle, R_OUT, R_OUT, clip_r=R_OUT - 0.3):
                if ESTILO and STYLE_TAPER_DEG:
                    # Segue a lateral inclinada, sempre 0,3 mm para dentro.
                    shell = [(z, surface_r(z) - 0.3) for z in (0.0, 0.55, 1.15, 1.8, TAPER_TOP)]
                    boolean(fin, revolve('Limite das aletas', shell), 'INTERSECT')
                    if not fin.data.polygons:
                        bpy.data.objects.remove(fin, do_unlink=True)
                        continue
                boolean(cradle, fin, 'UNION')
            if ESTILO and STYLE_EXIT_ROUND:
                boolean(cradle, exit_round_cutter(angle))
    # A janela sobe até o topo da parede, que fica abaixo do alto do USB-C.
    usb_bottom = LEDGE_Z + USB_Z - USB_H / 2
    usb_h = TOP_Z + 3 - usb_bottom
    usb_mid = usb_bottom + usb_h / 2
    boolean(cradle, radial_slot('USB-C', USB_W, usb_h, R_BORE - 1, R_OUT + 3,
                                USB_ANGLE, usb_mid, radius=1.2))
    grow = 2 * (USB_CHAMFER + 0.6)
    boolean(cradle, radial_frustum('Chanfro do USB-C', USB_W, usb_h, USB_W + grow, usb_h + grow,
                                   R_OUT - USB_CHAMFER, R_OUT + 0.6, USB_ANGLE,
                                   usb_mid, radius=1.2))
    if ESTILO and STYLE_ENGRAVE and with_floor:
        boolean(cradle, engraving())
    if with_floor:
        for x, y in BACK_BUTTON_HOLES:
            boolean(cradle, cylinder('Acesso traseiro', 4.5, -1, FLOOR + 1, x, y))
    return cradle


def make_fit_ring():
    ring = make_cradle(with_lugs=False, with_floor=False)
    keep = cylinder('Faixa', 2 * R_OUT + 4, LEDGE_Z - 1.5, TOP_Z + 1, segments=96)
    boolean(ring, keep, 'INTERSECT')
    ring.name = 'Anel de teste'
    return ring


def make_rail_coupon():
    """Três trilhos com folgas −0,15 / 0 / +0,15 mm (1, 2 e 3 marcas)."""
    pitch = 14.0
    plate = prism('Base', rounded_rect(CONN_LEN, 2 * pitch + 8, 1.0, 0, pitch), 0, 1.0, axis='z')
    for index, tol in enumerate((-0.15, 0.0, 0.15)):
        y0 = index * pitch - (CH_FRONT - 3.5)
        block = lug_block(90, back=CH_BACK - 3.5)
        cut = channel_cutter(90, tolerance=tol)
        nubs = bumps(90, tol)
        fins = support_fins(90, CH_FRONT - CH_LEAD_IN - 0.6, CONN_LEN / 2 - 0.6, tol)
        for obj in (block, cut, *nubs, *fins):
            obj.data.transform(Matrix.Translation((0, y0 - 0.0, 0)))
        boolean(block, cut)
        for nub in nubs + fins:
            boolean(block, nub, 'UNION')
        for mark in range(index + 1):
            dot = cylinder('Marca', 1.2, LUG_TOP - 0.4, LUG_TOP + 1,
                           -CONN_LEN / 2 + 2 + mark * 2, y0 + CH_BACK - 2, segments=16)
            boolean(block, dot)
        boolean(plate, block, 'UNION')
    plate.name = 'Trilhos de teste'
    return plate


# --- Exportação -------------------------------------------------------------
def validate_and_export(obj, filename):
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    try:
        assert bm.faces, f'{obj.name}: malha vazia'
        bad = [e for e in bm.edges if not (e.is_manifold and e.is_contiguous)]
        assert not bad, f'{obj.name}: {len(bad)} arestas não manifold'
        unseen = set(bm.faces)
        frontier = [unseen.pop()]
        while frontier:
            face = frontier.pop()
            for edge in face.edges:
                for neighbor in edge.link_faces:
                    if neighbor in unseen:
                        unseen.remove(neighbor)
                        frontier.append(neighbor)
        assert not unseen, f'{obj.name}: sólidos desconectados'
        volume = bm.calc_volume(signed=True)
        assert volume > 0, f'{obj.name}: volume não positivo'
    finally:
        bm.free()
    obj.data.calc_loop_triangles()
    verts = obj.data.vertices
    zmin = min(v.co.z for v in verts)
    lo = [min(v.co[i] for v in verts) for i in range(3)]
    hi = [max(v.co[i] for v in verts) for i in range(3)]
    with (OUTPUT_DIR / filename).open('wb') as out:
        out.write(b'Chronvs berco 2424S012C - mm'.ljust(80, b'\0'))
        out.write(struct.pack('<I', len(obj.data.loop_triangles)))
        for tri in obj.data.loop_triangles:
            pts = [verts[i].co.copy() for i in tri.vertices]
            for p in pts:
                p.z -= zmin
            out.write(struct.pack('<12fH', *tri.normal, *pts[0], *pts[1], *pts[2], 0))
    size = ' × '.join(f'{hi[i] - lo[i]:.2f}' for i in range(3))
    print(f'{filename}: {size} mm, {volume / 1000:.2f} cm³, '
          f'{len(obj.data.loop_triangles)} triângulos, malha fechada', flush=True)


def render(cradle, filename, exploded):
    def tint(obj, rgba):
        obj.color = rgba

    side = exploded == 'side'
    top = exploded == 'top'
    bottom = exploded == 'bottom'
    exploded = exploded is True

    tint(cradle, (0.10, 0.20, 0.17, 1))
    lift = 16 if exploded else 0
    body = revolve('Carcaça', [(LEDGE_Z, R_BORE - CLEARANCE - BODY_BOTTOM_ROUND),
                               (LEDGE_Z + BODY_BOTTOM_ROUND, R_BORE - CLEARANCE),
                               (BODY_TOP - 0.5, R_BORE - CLEARANCE),
                               (BODY_TOP, R_BORE - CLEARANCE - 0.6)], segments=96)
    body.location.z = lift
    tint(body, (0.03, 0.03, 0.03, 1))
    glass = cylinder('Vidro', 36, BODY_TOP - 0.1, BODY_TOP + 0.05, segments=96)
    glass.location.z = lift
    tint(glass, (0.05, 0.09, 0.08, 1))
    for i in range(12):
        a = i * math.tau / 12
        mark = cylinder('Índice', 1.4 if i % 3 == 0 else 0.8, BODY_TOP, BODY_TOP + 0.12,
                        14 * math.sin(a), 14 * math.cos(a), segments=16)
        mark.location.z = lift
        tint(mark, (0.94, 0.74, 0.29, 1))
    battery = prism('Bateria', rounded_rect(31, 12.5, 1.0), FLOOR + 0.2, FLOOR + 5.2, axis='z')
    battery.location.z = lift * 0.45
    tint(battery, (0.80, 0.80, 0.78, 1))
    for angle in LUG_ANGLES:
        strap = prism('Pulseira', rounded_rect(18, 2.6, 1.2, 0, 0), -CONN_LEN / 2 + 0.5,
                      CONN_LEN / 2 - 0.5, angle)
        off = CH_BACK + 9.3 + (14 if exploded else 0)
        ra = math.radians(angle)
        strap.location = (off * math.cos(ra), off * math.sin(ra), CH_Z)
        tint(strap, (0.32, 0.58, 0.62, 1))
    if top:
        bpy.ops.object.camera_add(location=(0, 0, 120))
        target = None
    elif bottom:
        # Relógio virado de lado, com as 12h para cima, como se lê o fundo.
        bpy.ops.object.camera_add(location=(0, 0, -120), rotation=(0, math.pi, 0))
        target = None
    elif side:
        bpy.ops.object.camera_add(location=(120, 0, 9))
        target = Vector((0, 0, 9))
    else:
        bpy.ops.object.camera_add(location=(70, -85, 80 if not exploded else 95))
        target = Vector((0, 0, 8 + lift * 0.4))
    cam = bpy.context.object
    if target is not None:
        cam.rotation_euler = (target - cam.location).to_track_quat('-Z', 'Y').to_euler()
    cam.data.type = 'ORTHO'
    cam.data.ortho_scale = 95 if exploded else (66 if side or top or bottom else 80)
    scene = bpy.context.scene
    scene.camera = cam
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.display.shading.light = 'STUDIO'
    scene.display.shading.color_type = 'OBJECT'
    scene.display.shading.show_cavity = True
    if scene.world is None:
        scene.world = bpy.data.worlds.new('Mundo')
    scene.display.shading.background_type = 'WORLD'
    scene.world.color = (0.32, 0.35, 0.33)
    scene.render.resolution_x = 1000
    scene.render.resolution_y = 900
    scene.render.filepath = str(OUTPUT_DIR / filename)
    bpy.ops.render.render(write_still=True)


def clear():
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)


def main():
    global ESTILO, BUILTIN_SUPPORT
    clear()
    print(f'Berço: Ø {2 * R_OUT:.1f} mm (também de ponta a ponta), altura {TOP_Z:.1f} mm, '
          f'bateria até ±{BAY_HALF:.1f} mm', flush=True)
    validate_and_export(make_cradle(), 'berco.stl')
    validate_and_export(make_fit_ring(), 'teste-anel.stl')
    validate_and_export(make_rail_coupon(), 'teste-trilhos.stl')
    ESTILO = True
    clear()
    validate_and_export(make_cradle(), 'berco-estilo.stl')
    ESTILO = False
    if '--preview' in sys.argv:
        # As imagens mostram o berço montado, já sem as aletas de suporte.
        BUILTIN_SUPPORT = False
        for name, exploded in (('preview-montado.png', False), ('preview-explodido.png', True),
                               ('preview-lateral.png', 'side'), ('preview-cima.png', 'top')):
            clear()
            render(make_cradle(), name, exploded)
        ESTILO = True
        for name, mode in (('preview-estilo-montado.png', False),
                           ('preview-estilo-lateral.png', 'side'),
                           ('preview-estilo-fundo.png', 'bottom')):
            clear()
            render(make_cradle(), name, mode)
        ESTILO = False


if __name__ == '__main__':
    main()
