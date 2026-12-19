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
WALL_COVER = BODY_H / 2  # A parede cobre a metade de baixo da carcaça.
RIB_COUNT = 12          # Posições de nervura; as duas junto ao USB-C são omitidas.
RIB_D = 1.2
RIB_INTERFERENCE = 0.10  # Quanto cada nervura aperta a carcaça além da folga.
WALL = 1.8              # Espessura da parede lateral.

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

# --- Trilho para pulseira com conector estilo Apple Watch -------------------
LUG_ANGLES = (90, 270)  # Fixos: o contorno esculpido põe as alças às 12h e 6h.
CONN_LEN = 31.0         # Largura da ponta da pulseira (medida: 31 mm).
CH_INNER_H = 5.0        # Altura interna do trilho.
CH_INNER_D = 3.6        # Profundidade interna; com o lábio, 4,5 dos 5 mm da ponta.
CH_MOUTH_H = 3.7        # Abertura por onde sai a pulseira (medida: 3–3,5 mm).
CH_LIP = 0.9            # Espessura dos lábios que retêm o conector.
CH_BACK_WALL = 1.2      # Parede entre o trilho e a carcaça.
CH_Z = 4.3              # Altura do centro do trilho (pulseira perto do pulso).
DETENT_D = 1.8          # Furo central da trava; empurre com um clipe para soltar.

# --- Acabamento ------------------------------------------------------------
# Vista de cima: as laterais saem tangentes ao corpo às 3h e às 9h e descem em
# curva suave até as pontas das alças (curva de Bézier).
SIDE_PULL_OUT = 0.50    # Quanto a curva acompanha o corpo antes de virar (× comprimento).
SIDE_PULL_IN = 0.30     # Quanto a curva chega reta à ponta da alça (× comprimento).
LUG_CORNER = 2.0        # Arredondamento dos cantos das pontas.
SHOULDER_END = 23.0     # Vista lateral: até onde a ponta da alça recua no topo.
SHOULDER_TAPER = 0.6    # Quanto o contorno afina até o topo.
TOP_BEVEL = 0.8         # Bisel a 45° na borda superior.
USB_CHAMFER = 0.5       # Chanfro externo da janela do USB-C.

EPS = 0.02

# Derivadas
R_BORE = BODY_D / 2 + CLEARANCE
R_OUT = R_BORE + WALL
R_BAY = R_BORE - LEDGE_W
LEDGE_Z = FLOOR + BAY_H
BODY_TOP = LEDGE_Z + BODY_H
TOP_Z = LEDGE_Z + WALL_COVER
CH_BACK = R_BORE + CH_BACK_WALL
CH_FRONT = CH_BACK + CH_INNER_D + CH_LIP
LUG_TOP = CH_Z + CH_INNER_H / 2 + 1.4
# Arredondamento da base, como (altura, recuo radial): mesmo perfil no corpo e nas alças.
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


def radial_slot(name, width, height, r0, r1, angle, z, radius=1.0):
    pts = rounded_rect(width, height, radius, 0, z)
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


def cushion_polygon(front, d=0.0, steps=40):
    """Contorno do desenho, visto de cima, deslocado d para fora (+) ou dentro (−)."""
    w, rc = CONN_LEN / 2, LUG_CORNER
    p0, p3 = (R_OUT, 0.0), (w, front - rc)
    p1 = (R_OUT, SIDE_PULL_OUT * front)
    p2 = (w, front - rc - SIDE_PULL_IN * front)
    quadrant = []
    for i in range(steps):
        t = i / steps
        m = 1 - t
        quadrant.append(tuple(m ** 3 * p0[k] + 3 * m * m * t * p1[k]
                              + 3 * m * t * t * p2[k] + t ** 3 * p3[k] for k in range(2)))
    for i in range(9):
        a = math.pi / 2 * i / 8
        quadrant.append((w - rc + rc * math.cos(a), front - rc + rc * math.sin(a)))
    upper = quadrant + [(-x, y) for x, y in reversed(quadrant)][1:]
    poly = upper + [(x, -y) for x, y in reversed(upper)][1:-1]
    if d:
        n = len(poly)
        moved = []
        for i in range(n):
            (ax, ay), (bx, by) = poly[i - 1], poly[(i + 1) % n]
            tx, ty = bx - ax, by - ay
            length = math.hypot(tx, ty)
            moved.append((poly[i][0] + d * ty / length, poly[i][1] - d * tx / length))
        poly = moved
    return poly


RAYS = 360


def plan_outline(front=None, d=0.0, circle_d=None):
    """Une o corpo circular e o contorno do desenho, amostrados por raios."""
    poly = cushion_polygon(CH_FRONT if front is None else front, d)
    n = len(poly)
    points = []
    for k in range(RAYS):
        a = k * math.tau / RAYS
        ux, uy = math.cos(a), math.sin(a)
        best = R_OUT + (d if circle_d is None else circle_d)
        for i in range(n):
            (ax, ay), (bx, by) = poly[i], poly[(i + 1) % n]
            ex, ey = bx - ax, by - ay
            den = ux * ey - uy * ex
            if abs(den) < 1e-12:
                continue
            t = (ax * ey - ay * ex) / den
            u = (ax * uy - ay * ux) / den
            if t > 0 and -1e-9 <= u <= 1 + 1e-9:
                best = max(best, t)
        points.append((best * ux, best * uy))
    return points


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
def lug_block(angle, length=CONN_LEN, back=R_BORE - 5.0):
    """Bloco da alça; o perfil fica no plano radial (y = distância do centro)."""
    f, t = CH_FRONT, LUG_TOP
    profile = [(back, 0), (f - 0.8, 0), (f, 0.8), (f, t - 1.0), (f - 1.0, t), (back, t)]
    return prism('Alça', profile, -length / 2, length / 2, angle)


def channel_cutter(angle, length=CONN_LEN, tolerance=0.0):
    """Trilho do conector, com teto em duas águas a 45°.

    Só o lábio superior da boca fica no ar ao imprimir; o resto do teto
    cresce a partir dele e da parede do fundo.
    """
    h = CH_INNER_H / 2 + tolerance
    m = CH_MOUTH_H / 2 + tolerance
    b, d = CH_BACK, CH_BACK + CH_INNER_D + tolerance
    c = CH_Z
    front_slope = h - m                     # Do lábio superior até o teto.
    back_slope = min(d - b - front_slope, 2 * h - 0.6)
    peak = d - front_slope
    profile = [
        (b + 0.5, c - h), (d, c - h),            # piso
        (d, c - m), (CH_FRONT + 1, c - m),       # lábio inferior e boca
        (CH_FRONT + 1, c + m), (d, c + m),       # boca e lábio superior
        (peak, c + h),                           # água da frente
        (b + back_slope, c + h),                 # (largura zero quando as águas se encontram)
        (b, c + h - back_slope),                 # água do fundo
        (b, c - h + 0.5),
    ]
    if abs(peak - (b + back_slope)) < 1e-6:
        del profile[7]
    return prism('Trilho', profile, -length / 2 - 1, length / 2 + 1, angle)


def detent_cutter(angle):
    r = (CH_BACK + CH_BACK + CH_INNER_D) / 2
    a = math.radians(angle)
    return cylinder('Trava', DETENT_D, -1.0, CH_Z - CH_INNER_H / 2 + 0.5,
                    r * math.cos(a), r * math.sin(a), segments=24)


def make_outer():
    """Corpo e alças numa só superfície: contorno do desenho que recua no topo."""
    layers = [(z, plan_outline(None, d)) for z, d in BOTTOM_EDGE]
    start = LUG_TOP - 1.0
    rise = TOP_Z - TOP_BEVEL - start
    run = CH_FRONT - SHOULDER_END
    steps = 28
    for i in range(1, steps + 1):
        a = math.pi / 2 * i / steps
        taper = -SHOULDER_TAPER * (i / steps) ** 2
        layers.append((start + rise * math.sin(a),
                       plan_outline(SHOULDER_END + run * math.cos(a), taper, 0.0)))
    layers.append((TOP_Z, plan_outline(SHOULDER_END, -SHOULDER_TAPER - TOP_BEVEL, -TOP_BEVEL)))
    return loft('Berço', layers)


def make_rib(angle):
    a = math.radians(angle)
    held = R_BORE + RIB_D / 2 - (CLEARANCE + RIB_INTERFERENCE)
    flush = R_BORE + RIB_D / 2
    layers = []
    # Pontas chanfradas: a de baixo imprime sem suporte, a de cima guia a carcaça.
    for z, r in ((LEDGE_Z + BODY_BOTTOM_ROUND, flush), (LEDGE_Z + BODY_BOTTOM_ROUND + 0.6, held),
                 (TOP_Z - 1.2, held), (TOP_Z - 0.4, flush)):
        pts = [(r * math.cos(a) + RIB_D / 2 * math.cos(i * math.tau / 20),
                r * math.sin(a) + RIB_D / 2 * math.sin(i * math.tau / 20)) for i in range(20)]
        layers.append((z, pts))
    return loft('Nervura', layers)


def make_cradle(with_lugs=True, with_floor=True):
    if with_lugs:
        cradle = make_outer()
    else:
        barrel = [(z, R_OUT + d) for z, d in BOTTOM_EDGE]
        barrel += [(TOP_Z - TOP_BEVEL, R_OUT), (TOP_Z, R_OUT - TOP_BEVEL)]
        cradle = revolve('Berço', barrel)
    inner = [
        (FLOOR if with_floor else -1.0, R_BAY), (LEDGE_Z, R_BAY),
        (LEDGE_Z, R_BORE - BODY_BOTTOM_ROUND),
        (LEDGE_Z + BODY_BOTTOM_ROUND, R_BORE),
        (TOP_Z - 0.4, R_BORE),
        (TOP_Z, R_BORE + 0.4),                    # entrada chanfrada
        (TOP_Z + 1.0, R_BORE + 1.4),
    ]
    boolean(cradle, revolve('Interior', inner))
    for i in range(RIB_COUNT):
        offset = (i + 0.5) * 360 / RIB_COUNT
        if min(offset, 360 - offset) < 25:
            continue  # Sem nervura junto da janela do USB-C.
        boolean(cradle, make_rib(USB_ANGLE + offset), 'UNION')
    if with_lugs:
        for angle in LUG_ANGLES:
            boolean(cradle, channel_cutter(angle))
            boolean(cradle, detent_cutter(angle))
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
        det = detent_cutter(90)
        for obj in (block, cut, det):
            obj.data.transform(Matrix.Translation((0, y0 - 0.0, 0)))
        boolean(block, cut)
        for mark in range(index + 1):
            dot = cylinder('Marca', 1.2, LUG_TOP - 0.4, LUG_TOP + 1,
                           -CONN_LEN / 2 + 2 + mark * 2, y0 + CH_BACK - 2, segments=16)
            boolean(block, dot)
        boolean(plate, block, 'UNION')
        boolean(plate, det)  # Depois da base, para o furo da trava atravessar.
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
    battery = prism('Bateria', rounded_rect(12.5, 31, 1.0), FLOOR + 0.2, FLOOR + 5.2, axis='z')
    battery.location.z = lift * 0.45
    tint(battery, (0.80, 0.80, 0.78, 1))
    for angle in LUG_ANGLES:
        strap = prism('Pulseira', rounded_rect(18, 2.6, 1.2, 0, 0), -CONN_LEN / 2 + 0.5,
                      CONN_LEN / 2 - 0.5, angle)
        off = CH_FRONT + 7 + (10 if exploded else 0)
        ra = math.radians(angle)
        strap.location = (off * math.cos(ra), off * math.sin(ra), CH_Z - 1.0)
        tint(strap, (0.32, 0.58, 0.62, 1))
    if top:
        bpy.ops.object.camera_add(location=(0, 0, 120))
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
    cam.data.ortho_scale = 95 if exploded else (66 if side or top else 80)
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
    clear()
    print(f'Berço: Ø {2 * R_OUT:.1f} mm, altura {TOP_Z:.1f} mm, '
          f'alça a alça {2 * CH_FRONT:.1f} mm', flush=True)
    validate_and_export(make_cradle(), 'berco.stl')
    validate_and_export(make_fit_ring(), 'teste-anel.stl')
    validate_and_export(make_rail_coupon(), 'teste-trilhos.stl')
    if '--preview' in sys.argv:
        for name, exploded in (('preview-montado.png', False), ('preview-explodido.png', True),
                               ('preview-lateral.png', 'side'), ('preview-cima.png', 'top')):
            clear()
            render(make_cradle(), name, exploded)


if __name__ == '__main__':
    main()
