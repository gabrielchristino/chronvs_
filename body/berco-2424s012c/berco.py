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

# --- Placa sem a carcaça preta, copiando o encaixe da caixa original --------
# Como na caixa original, o vidro cobre tudo: placa e aba do USB-C ficam por
# baixo dele, e nada atravessa a parede por cima. O furo é reto, do diâmetro
# do vidro, até o piso sobre a bateria, onde o conjunto apoia.
GLASS_D = 39.5          # Vidro = diâmetro interno da caixa original (paquímetro).
GLASS_T = 1.0           # Vidro: igual ao fundo do degrau do topo (USB_TOP_STEP).
GLASS_RECESS = 0.0      # O vidro fica rente ao aro.
BODY_D = 38.0           # Placa (paquímetro).
TAB_W = 14.23           # Aba do USB-C (ficha); fica dentro do diâmetro do vidro.
BOARD_T = 4.0           # Placa com a tela, logo abaixo do vidro (paquímetro).
BODY_H = GLASS_T + BOARD_T  # Da frente do vidro ao verso da placa.
USB_T = 4.0             # USB-C, rente ao verso da placa (paquímetro).
SWITCH_T = 3.0          # Interruptor, rente ao verso da placa (paquímetro).
BODY_BOTTOM_ROUND = 0.3  # Usado na lateral inclinada da variante de estilo.

# --- Ajuste do encaixe ------------------------------------------------------
CLEARANCE = 0.15        # Folga radial em volta do vidro.
WALL_COVER = BODY_H + GLASS_RECESS  # Parede acima do verso da placa.
GLASS_TOP_D = 42.0      # Vidro de cima (paquímetro): maior que o furo, encaixa no degrau do topo.
GLASS_TOP_CLEAR = 0.25  # Folga radial do degrau: furos impressos saem um pouco menores.
USB_OUTER_WALL = 1.4    # Parede que sobra no vão do USB-C, sem o anel de dentro.
USB_TOP_STEP = 1.0      # Degrau na borda toda do topo, com o mesmo recuo (USB_RELIEF).
USB_GAP_DEG = 60.0      # Vão no anel de dentro, no lado do USB-C, do topo até USB_SHELF.
RIB_COUNT = 0           # Sem nervuras: o vidro é colado, como no original (12 as recoloca).
RIB_D = 1.0
RIB_INTERFERENCE = 0.05  # Aperto leve na borda do vidro.
WALL = 23.0 - (GLASS_D / 2 + CLEARANCE)  # Ø 46 mm: o de 44 ficou 2 mm menor que o vidro.
USB_RELIEF = WALL - USB_OUTER_WALL       # Espessura do anel de dentro.

# --- Bateria (501230: 5 × 12 × 30 mm nominal; medida com fita ~6 × 13 × 33) -
FLOOR = 1.0             # Espessura do fundo sob a bateria.
LAYER_H = 8.0           # Sob a placa: bateria alinhada ao USB-C, fios e conectores (sanduíche de 12 mm − placa).
OVER_SLOT_H = 2.5       # Peça mais alta sobre as fendas: botões e fios soldados (os dois plugues saem).
OVER_SLOT_CLEAR = 0.4   # Folga sobre ela.

# --- Orientação da placa no berço -------------------------------------------
# A bateria vai colada no verso, alinhada ao USB-C. Com o USB-C às 3h, ela
# fica entre as duas fendas e o interruptor cai perto das 6h.
BODY_TURN = 0.0         # Bateria alinhada ao USB-C: ela fica entre as fendas e o USB-C às 3h.

# --- Aberturas laterais -----------------------------------------------------
USB_ANGLE = 0 + BODY_TURN  # USB-C às 3h.
USB_W, USB_H = 9.1, 3.4    # Receptáculo de ~8,9 × 3,3; a de 9,2 × 3,6 com chanfro sobrou ~1 mm nas laterais e embaixo.
USB_TOP_GAP = 0.2       # Topo da janela abaixo do verso da placa: na de 10 × 4,4 o topo já alinhava.
USB_ROUND = 1.5         # Raio dos cantos da janela.
USB_SHELF = 0.0         # O alívio do USB-C desce até o teto das fendas (BAY_H).
# Na caixa original (11 mm), a janela de 4,5 mm começava 2 mm acima do fundo:
# o centro ficava 6,75 mm abaixo do aro. Aqui ela fica na mesma distância do aro.
# No primeiro berço impresso, o conector ficou no alto da janela: subiu 1 mm.
# A janela do USB-C e a do interruptor saem da placa: os dois ficam rentes
# ao verso dela, então os topos ficam alinhados.
# Interruptor liga/desliga: na borda, 90° no sentido horário a partir da aba
# (vista de frente), no verso da placa.
# Pela foto do verso da placa (vidro de 42 mm como escala), o centro do
# interruptor fica a 88° do centro do conector USB-C, no sentido horário
# visto pela frente.
# Impresso a 88°, o interruptor ficou meia largura (~2,2 mm) à direita da
# janela, vista de fora, e 1 mm acima: 82,5° e SWITCH_RAISE.
SWITCH_FROM_USB = 82.5
SWITCH_RAISE = 1.0      # Sobe o centro da janela em relação ao corpo de 3 mm.
SWITCH_ANGLE = USB_ANGLE - SWITCH_FROM_USB
SWITCH_W = 4.5          # Justa no interruptor; a de 6 × 3,4 ficou folgada.
SWITCH_H = SWITCH_T - 0.4  # Janela um pouco menor que o corpo do interruptor; a alavanca fica no meio.
BACK_BUTTON_HOLES = []  # Ex.: [(-10.0, -13.0)] para furos sob BOOT/RESET.

# --- Trilhos da pulseira (conector estilo Apple Watch) ---------------------
# As pontas da pulseira ficam por baixo da carcaça, às 12h e às 6h, ao lado
# da bateria, e entram deslizando pela lateral, de 3h ou de 9h. Nada sai do contorno redondo: de ponta a ponta mede o diâmetro.
LUG_ANGLES = (90, 270)
CONN_LEN = 31.0         # Largura da ponta da pulseira (medida: 31 mm).
# A ponta tem espessura uniforme (3–3,5 mm) e 5 mm de profundidade. O trilho é
# uma fenda justa, e três ressaltos no piso entram nas fendas pretas da ponta.
CH_INNER_H = 3.5        # Altura da fenda: 3,0 com piso fino ficou frouxa; 2,9 e 3,0 com piso reforçado não entraram.
CH_INNER_D = 5.2        # Profundidade: cobre toda a ponta de 5 mm.
CH_LEAD_IN = 0.4        # Chanfro de entrada na boca.
CH_FLOOR = 1.5          # Espessura sob a fenda: 1,2 flexionava; 1,8 deixava pouco espaço para os conectores.
CH_ROOF = 1.0           # Teto da fenda; acima dele sobram 3 mm até o verso da placa (conectores).
MOUTH_Y = 14.2          # Fim da ponta da pulseira, a partir do centro: deixa 7 mm de meia largura para a bateria.
BAY_WALL = 2.0          # Parede entre o compartimento e cada fenda: segura o piso.
BUMP_OFFSETS = ()      # Ressaltos de trava desligados (eram -7,5 / 0 / 7,5): a fenda justa já segura.
BUMP_FROM_TIP = 1.8     # Distância do fim da ponta até o centro das fendas.
BUMP_W, BUMP_L, BUMP_H = 1.0, 2.2, 0.45  # Largura, comprimento e altura de cada ressalto.

# Saída angulada: a ponta fica presa na fenda reta, e a passagem sob o aro
# desce STRAP_TILT graus, para a pulseira já sair abraçando o pulso.
STRAP_TILT = 25.0       # 0 deixa a saída reta.
EXIT_H = CH_INNER_H + 0.4  # Altura livre da passagem, medida na perpendicular.
EXIT_MIN_FLOOR = 0.8    # Abaixo disso, a cunha sob a pulseira é cortada até a mesa.
EXIT_LIP_FLAT = 3.5     # Últimos mm do teto da saída, até a face externa, ficam planos: o aro
                        # começa como uma ponte larga sobre as aletas, não como uma lasca solta.
EXIT_LIP_HALF = 9.05    # Meia largura do trecho plano: termina reto sobre a aleta de 8,75 mm.
EXIT_FLAT_ROOF = True   # Teto da saída reto, na altura do teto da fenda, até a face externa.
                        # Só o piso desce com a pulseira. O teto inclinado (e o lábio acima)
                        # caía em fios no aro impresso; reto, vira uma ponte sobre as aletas.
CAP_H = CH_INNER_H + 0.05  # Vão perpendicular sob a tampa: +0,2 ficou frouxo na altura.
CAP_MIN_T = 0.6         # A ponta fina da tampa é cortada onde ela teria menos que isso.
BAND_W = 22.0           # Pulseira fora da caixa (medida); no conector tem CONN_LEN.
BAND_TAPER_END = 20.2   # Onde ela chega a BAND_W: na face externa, em x = ±BAND_W/2.
CAP_SIDE_CLEAR = 0.7    # Folga entre as abas laterais e a borda da pulseira (0,5 justo, 0,7 bom).
CAP_INSET = 0.25        # Face externa da tampa recuada para dentro da caixa: melhor menor que sobrando.
CAP_SLOT_CLEAR = 0.35   # Folga no piso da fenda e da rampa, no fundo da fenda e no corte da cunha (0,2 justo, 0,35 bom).
CAP_TOP_CLEAR = 0.05    # Folga entre a tampa e o teto: 0,15 ficou frouxo na altura.
# --- Suporte de mesa (suporte-mesa.stl) --------------------------------------
# Um "pulso" em C em balanço, preso só por uma parede lateral, para dois
# relógios lado a lado (o Chronvs e outro). A ponta livre deixa a pulseira
# fechada entrar deslizando de lado e abraçar o C, com a caixa em cima. O STL
# sai com a parede na mesa e o C para cima, como imprime: sem balanço.
STAND_W = 110.0         # Comprimento do C: dois relógios de até ~50 mm, com folga.
STAND_R = 25.0          # Raio externo do C (o "pulso"); a pulseira abraça este lado.
STAND_T = 3.0           # Espessura da lâmina, da base e da parede.
STAND_RIM = 1.5         # A parede passa do C em volta, como uma aba.
STAND_CLEAR = 10.0      # Vão entre o C e a base, para a parte de baixo da pulseira.
STAND_ARC = (-40.0, 220.0)  # Trecho do C (graus; 90 = topo): aberto embaixo, como um C deitado.
STAND_BASE_FRONT = 15.0  # Quanto a base passa do C na frente.
EDGE_WALL = True        # Parede fina sob a borda do teto reto, rente à face externa.
EDGE_WALL_INSET = 0.0   # Rente à face externa: a 0,3 mm só tocava 0,1 mm do perímetro da ponte.
# Além dela, o teto sobe a 45° para os lados e para fora, sem patamar: as
# pontas nascem presas à lente e não há degrau invertido nos cantos.

# --- Suporte desenhado no modelo -----------------------------------------
# Aletas finas dentro de cada fenda seguram o teto plano durante a impressão.
# Ficam SUP_GAP abaixo do teto (uma camada de ar): o teto é impresso como ponte
# e não gruda. Depois, quebre cada aleta no piso e puxe pela saída.
# Desligue o suporte automático do fatiador.
BUILTIN_SUPPORT = True
SUP_W = 0.6             # Espessura de cada aleta (uma linha com bico de 0,4 mm).
SUP_PITCH = 2.5         # Distância entre aletas, fora dos ressaltos; com 3,75 o teto cedeu entre elas.
SUP_GAP = 0.2           # Ar entre a aleta e o teto: igual à altura de camada.
SUP_SLOPE_GAP = 0.4     # Ar entre a aleta e as faces inclinadas da saída (piso e teto).
SUP_SIDE_GAP = 0.8      # Ar entre a aleta e o corte vertical da cunha, na mesa.
SUP_CLEAR = 1.0         # Distância da parede do fundo da fenda: 0,4 deixava cicatriz na parede.
SUP_OUT = 4.0           # Quanto as aletas da saída avançam para fora do berço, na mesa.
SUP_FOOT_H = 1.0        # Altura mínima desse pé externo.
# Nas laterais da saída (perto das 3h e 9h), a borda corre quase paralela às
# aletas acima e ficaria no ar. Aletas curtas, apontadas para o centro,
# atravessam a borda ali. Uma aleta contínua em arco apoiava, mas grudou ao
# longo da borda e machucou a peça ao sair.
SIDE_FIN_ANGLES = ()   # Aletas diagonais desligadas (eram 27,5…65°): com a base reta, a borda não precisa delas.
SIDE_FIN_LEN = 4.0      # Comprimento de cada aleta, da borda para dentro.
SIDE_FIN_INSET = 0.25   # Distância da ponta da aleta até a face externa.

# --- Estilo -----------------------------------------------------------------
# Acabamento da caixa impressa e aprovada. Cada recurso liga e desliga sozinho.
STYLE_TAPER_DEG = 6.0   # Lateral estreita para baixo (0 desliga); mais que isso expõe os cantos da pulseira.
STYLE_TOP_TAPER_DEG = 6.0  # A mesma inclinação para cima, do apoio da placa até o topo (0 desliga).
STYLE_KNURL = True      # Estrias verticais no alto do aro.
KNURL_COUNT = 60
KNURL_H = 3.0           # Altura da faixa serrilhada, a partir do topo.
KNURL_DEPTH = 0.25      # Rasa: as estrias afinam a parede.
STYLE_EXIT_ROUND = 0.8  # Arredonda as saídas retas da pulseira; ignorado com STRAP_TILT (0 desliga).
STYLE_ENGRAVE = ''  # Gravação no fundo, espelhada para ler por baixo ('' desliga).
ENGRAVE_SIZE = 6.5
ENGRAVE_DEPTH = 0.4

ESTILO = True           # False tira lateral inclinada, estrias e gravação de uma vez.

# --- Acabamento ------------------------------------------------------------
TOP_BEVEL = 0.5         # Bisel a 45° na borda superior (a borda em volta do vidro tem 1,75 mm).
TOP_ROUND = 1.0         # Raio do topo arredondado no lugar do bisel (0 volta ao bisel). Com a
                        # lateral de cima inclinada, deixa ~0,35 mm de borda plana antes do degrau do vidro.
USB_CHAMFER = 0.0       # Sem chanfro: alargava a janela; o rebaixo do plugue já guia o cabo.
USB_PLUG_W, USB_PLUG_H = 12.5, 7.0  # Rebaixo externo para a capa do plugue do cabo.
USB_PLUG_DEPTH = 0.8    # Profundidade do rebaixo: sobram 0,6 mm em volta da janela (0 desliga).

EPS = 0.02

# --- Variante fina (--fino) --------------------------------------------------
# Relógio mais leve e menor, gerado em arquivos à parte (berco-fino.stl e
# tampa-saida-fino.stl); sem --fino, nada muda e a caixa aprovada continua igual.
# Sem aro: o vidro de cima (42 mm) apoia sobre o topo da caixa e cobre a
# borda toda; de frente, só se vê o vidro. Pensada para camadas de 0,08 mm e
# linhas de 0,42 mm.
FINO = '--fino' in sys.argv
if FINO:
    # 1ª impressão (Ø 41,9, parede de 1,05 sem anel de dentro): mais leve e
    # agradável, mas sem a sobra de dentro o USB-C empurrou a placa e o vidro
    # ficou desalinhado com a caixa. Agora a caixa cresce 2 linhas para fora
    # (FINO_EXTRA) em toda a volta: essa sobra é o anel de dentro, com o corte
    # no lado do USB-C, como na caixa aprovada. O vidro apoia sobre o topo.
    LINE_W = 0.42
    FINO_EXTRA = 2 * LINE_W
    GLASS_TOP_T = 1.0       # Vidro de cima: antes ficava no degrau de 1 mm, rente ao aro.
    R_OUT_FINO = GLASS_TOP_D / 2 - 0.05 + FINO_EXTRA   # Ø 43,6.
    WALL = R_OUT_FINO - (GLASS_D / 2 + CLEARANCE)
    USB_OUTER_WALL = WALL - FINO_EXTRA   # ~1,05 mm no corte do USB-C.
    USB_RELIEF = FINO_EXTRA
    USB_PLUG_DEPTH = 0.0    # Sem rebaixo do plugue: a parede do USB-C já é fina.
    USB_TOP_STEP = 0.0      # Sem degrau: o vidro fica por cima; o corte do USB-C vai até o topo.
    WALL_COVER = WALL_COVER - GLASS_TOP_T  # A caixa para onde o vidro começa.
    FLOOR = 0.64            # 8 camadas de 0,08 sob a bateria.
    CH_FLOOR = 1.2          # 15 camadas: aguentou na 1ª impressão fina.
    STYLE_TAPER_DEG = 2.0
    STYLE_TOP_TAPER_DEG = 0.0
    KNURL_DEPTH = 0.2
    TOP_ROUND = 0.4
    ENGRAVE_DEPTH = 0.24    # 3 camadas: sobram 0,4 mm de fundo sob a gravação.
SUFFIX = '-fino' if FINO else ''

# Derivadas
R_BORE = GLASS_D / 2 + CLEARANCE      # Furo do vidro.
R_OUT = R_BORE + WALL
R_BAY = R_BORE                        # Sem degrau: o furo é reto até o fundo.
BAY_H = CH_FLOOR + CH_INNER_H + CH_ROOF - FLOOR  # O furo desce até o teto das fendas (MOUTH_TOP).
R_BATT = R_BORE - 0.05                # Faixa da bateria até a parede: cabe o corpo do USB-C, sem rebaixo.
# O verso da placa fica acima da bateria e também acima da peça mais alta que
# cai sobre as fendas (conectores a ~9–14 mm do centro, nas 6h e 12h).
LEDGE_Z = max(FLOOR + LAYER_H, FLOOR + BAY_H + OVER_SLOT_H + OVER_SLOT_CLEAR)
BODY_TOP = LEDGE_Z + BODY_H
TOP_Z = LEDGE_Z + WALL_COVER
GLASS_Z = BODY_TOP - GLASS_T          # Degrau onde o vidro apoia.
CH_Z = CH_FLOOR + CH_INNER_H / 2
CH_FRONT = MOUTH_Y
CH_BACK = CH_FRONT - CH_INNER_D
MOUTH_TOP = CH_Z + CH_INNER_H / 2 + CH_ROOF
BAY_HALF = CH_BACK - BAY_WALL     # Meia largura do compartimento entre as fendas.
# Perfil da base, como (altura, recuo radial). Reto: o arredondamento antigo
# [(0, -0,9), (0,55, -0,45), (1,15, -0,13), (1,8, 0)] deixava cicatrizes onde
# as aletas encostavam na borda curva.
BOTTOM_EDGE = [(0.0, 0.0), (1.8, 0.0)]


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


def exit_geometry():
    """Linhas da passagem angulada: piso e teto como funções de y."""
    f = CH_FRONT
    floor = CH_Z - CH_INNER_H / 2
    t = math.tan(math.radians(STRAP_TILT))
    hv = EXIT_H / math.cos(math.radians(STRAP_TILT))
    y_cut = f + (floor - EXIT_MIN_FLOOR) / t
    return f, floor, t, hv, y_cut


def exit_lip():
    """Início (y) e altura (z) do trecho plano no fim do teto da saída."""
    f, floor, t, hv, _ = exit_geometry()
    y_lip = R_OUT - EXIT_LIP_FLAT
    return y_lip, floor + hv - (y_lip - f) * t


def tilted_exit_cutter(angle):
    """Passagem que desce da boca da fenda até fora do aro."""
    f, floor, t, hv, y_cut = exit_geometry()
    y_lip, z_lip = exit_lip()
    far = R_OUT + 3
    # O teto da saída não sobe acima do teto da fenda: segue reto até
    # encontrar a rampa (y_k) e só então desce. Antes, subia 0,8 mm na boca e
    # deixava um degrau invertido, um teto solto no ar.
    roof = CH_Z + CH_INNER_H / 2
    y_k = f + (floor + hv - roof) / t
    profile = [(f, floor), (y_cut, EXIT_MIN_FLOOR), (y_cut, -1.0), (far, -1.0),
               (far, floor + hv - (far - f) * t), (y_k, roof), (f, roof)]
    cutter = prism('Saída angulada', profile, -R_OUT - 2, R_OUT + 2, angle)
    # Trecho plano no fim do teto, de |x| < EXIT_LIP_HALF. Fora dele, o teto
    # sobe a 45° com |x| − EXIT_LIP_HALF e com y − y_lip, o que for menor:
    # contínuo nas duas bordas, sem patamar nem degrau.
    if EXIT_FLAT_ROOF:
        # Teto reto até fora do aro: apaga a descida do teto e o lábio.
        flat = [(f, floor), (y_cut, EXIT_MIN_FLOOR), (y_cut, -1.0), (far, -1.0),
                (far, roof), (f, roof)]
        bpy.data.objects.remove(cutter, do_unlink=True)
        return prism('Saída angulada', flat, -R_OUT - 2, R_OUT + 2, angle)
    w, x0 = R_OUT + 2, EXIT_LIP_HALF
    lip = [(-w, -1.0), (w, -1.0), (w, z_lip + (w - x0)),
           (x0, z_lip), (-x0, z_lip), (-w, z_lip + (w - x0))]
    lip = prism('Lábio', lip, -far, -(y_lip - 0.5), angle - 90)
    ramp = [(y_lip - 0.5, -1.0), (far, -1.0), (far, z_lip + (far - y_lip)), (y_lip, z_lip),
            (y_lip - 0.5, z_lip)]
    boolean(lip, prism('Rampa do lábio', ramp, -w - 1, w + 1, angle), 'INTERSECT')
    boolean(cutter, lip, 'UNION')
    return cutter


def tilted_fin(angle, x, y0, y1, roof):
    """Aleta que acompanha o piso e o teto da saída angulada.

    Passa da borda do berço em SUP_OUT, apoiada na mesa: o pé externo firma a
    aleta e não toca a peça, porque fica sempre abaixo da linha do teto.
    """
    f, floor, t, hv, y_cut = exit_geometry()
    gap = SUP_GAP
    y_end = y1 + SUP_OUT
    # Na rampa, a aleta não encosta na peça: fica SUP_SLOPE_GAP acima do piso
    # inclinado e SUP_SIDE_GAP à frente do corte vertical da cunha. Fundida
    # ali, ela fazia ondinhas na parede, uma por aleta.
    sg = SUP_SLOPE_GAP
    yc = y_cut + SUP_SIDE_GAP
    pts = [(y0, floor - 0.05), (f, floor - 0.05), (f, floor + sg)]
    ye = min(y_end, yc)
    pts.append((ye, floor - (ye - f) * t + sg))
    if y_end > yc:
        pts += [(yc, 0.0), (y_end, 0.0)]
    # Topo: SUP_SLOPE_GAP sob o teto inclinado e SUP_GAP sob o trecho plano.
    if EXIT_FLAT_ROOF:
        # Teto reto: a aleta fica SUP_GAP abaixo dele até o pé externo.
        pts += [(y_end, roof - gap), (y0, roof - gap)]
        return prism('Aleta', pts, x - SUP_W / 2, x + SUP_W / 2, angle)
    y_lip, z_lip = exit_lip()
    top_f = floor + hv - max(gap, SUP_SLOPE_GAP)
    if y_end > y_lip:
        z_top = max(z_lip - gap, SUP_FOOT_H)
        pts += [(y_end, z_top), (y_lip, z_top), (y_lip, top_f - (y_lip - f) * t)]
    else:
        pts.append((y_end, top_f - (y_end - f) * t))
    # Reto sob o teto da fenda até encontrar a rampa, como na saída.
    y_k = f + (top_f - (roof - gap)) / t
    pts += [(y_k, roof - gap), (y0, roof - gap)]
    return prism('Aleta', pts, x - SUP_W / 2, x + SUP_W / 2, angle)


def support_fins(angle, y_end, half_len, tolerance=0.0, clip_r=None, tilted=False):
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
        if y1 - y0 >= 2.0 and tilted and y1 > CH_FRONT + 0.5:
            for sx in (x, -x):
                fins.append(tilted_fin(angle, sx, y0, y1, roof))
        elif y1 - y0 >= 2.0:
            for sx in (x, -x):
                rect = [(sx - SUP_W / 2, y0), (sx + SUP_W / 2, y0),
                        (sx + SUP_W / 2, y1), (sx - SUP_W / 2, y1)]
                fins.append(prism('Aleta', rect, floor - 0.05, roof - SUP_GAP, angle, axis='z'))
        k += 1
    return fins


def edge_wall(angle):
    """Parede fina em arco sob a borda do teto reto da saída.

    Fica EDGE_WALL_INSET para dentro da face externa e SUP_GAP abaixo do teto,
    apoiada na mesa (ou no piso da fenda, nas pontas). As aletas a cruzam.
    """
    r1 = R_OUT - EDGE_WALL_INSET
    wall = revolve('Parede da borda', [(0.0, r1), (TOP_Z, r1)])
    boolean(wall, revolve('Vão da parede', [(-1.0, r1 - SUP_W), (TOP_Z + 1, r1 - SUP_W)]))
    air = channel_cutter(angle, length=2 * R_OUT + 4, exit_to=CH_FRONT + 0.3)
    boolean(air, tilted_exit_cutter(angle), 'UNION')
    air.data.transform(Matrix.Translation((0, 0, -SUP_GAP)))
    boolean(wall, air, 'INTERSECT')
    # Longe da parede do fundo da fenda, como as aletas.
    y0 = CH_BACK + SUP_CLEAR
    keep = [(y0, -2.0), (R_OUT + 3, -2.0), (R_OUT + 3, TOP_Z), (y0, TOP_Z)]
    boolean(wall, prism('Limite da parede', keep, -R_OUT - 3, R_OUT + 3, angle), 'INTERSECT')
    return wall


def side_fins(angle):
    """Aletas curtas e radiais sob a borda, nas laterais da saída da fenda.

    Cada uma segue o teto (reto ou inclinado) SUP_GAP abaixo dele e se apoia
    no piso, como as outras aletas.
    """
    zs = [0.0, 0.55, 1.15, 1.8, TAPER_TOP, TOP_Z]
    fins = []
    for phi in SIDE_FIN_ANGLES:
        for side in (-1, 1):
            r1 = R_OUT + 1.0
            rect = [(-SUP_W / 2, R_OUT - SIDE_FIN_INSET - SIDE_FIN_LEN), (SUP_W / 2, R_OUT - SIDE_FIN_INSET - SIDE_FIN_LEN),
                    (SUP_W / 2, r1), (-SUP_W / 2, r1)]
            fin = prism('Aleta lateral', rect, -0.5, TOP_Z, angle + side * phi, axis='z')
            shell = revolve('Limite', [(z, surface_r(z) - SIDE_FIN_INSET) for z in zs], segments=160)
            boolean(fin, shell, 'INTERSECT')
            if STRAP_TILT:
                air = channel_cutter(angle, length=2 * R_OUT + 4, exit_to=CH_FRONT + 0.3)
                boolean(air, tilted_exit_cutter(angle), 'UNION')
            else:
                air = channel_cutter(angle, length=2 * R_OUT + 4, exit_to=R_OUT + 2)
            air.data.transform(Matrix.Translation((0, 0, -SUP_GAP)))
            boolean(fin, air, 'INTERSECT')
            if fin.data.polygons:
                fins.append(fin)
            else:
                bpy.data.objects.remove(fin, do_unlink=True)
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


def top_taper(z):
    """Recuo da lateral de cima na altura z (linear, também acima do topo)."""
    if ESTILO and STYLE_TOP_TAPER_DEG:
        return math.tan(math.radians(STYLE_TOP_TAPER_DEG)) * max(0.0, z - TAPER_TOP)
    return 0.0


def surface_r(z):
    """Raio da face externa na altura z, com as inclinações do estilo."""
    taper = 0.0
    if ESTILO and STYLE_TAPER_DEG:
        taper = math.tan(math.radians(STYLE_TAPER_DEG)) * max(0.0, TAPER_TOP - z)
    return R_OUT + edge_offset(z) - taper - top_taper(z)


def knurl_cutter():
    """Anel com dentes para dentro: subtraído, deixa estrias arredondadas."""
    z0, z1 = TOP_Z - KNURL_H, TOP_Z + 1.0
    n = KNURL_COUNT * 24 + 7   # Número de pontos que não coincide com a malha do berço.
    pts = []
    for i in range(n):
        a = i * math.tau / n
        f = max(0.0, math.cos(KNURL_COUNT * a))
        r = R_OUT + 0.08 - (KNURL_DEPTH + 0.08) * f
        pts.append((r * math.cos(a), r * math.sin(a)))
    ring = cylinder('Serrilha', 2 * R_OUT + 4, z0, z1, segments=150)
    star = prism('Estrelas', pts, z0 - 1, z1 + 1, axis='z')
    # As estrias acompanham a lateral de cima inclinada, com a mesma profundidade.
    for v in star.data.vertices:
        k = (R_OUT - top_taper(v.co.z)) / R_OUT
        v.co.x *= k
        v.co.y *= k
    boolean(ring, star)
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
    bay = cylinder('Compartimento', 2 * R_BATT, bottom, FLOOR + BAY_H + 0.3, segments=192)
    clip = prism('Limite', rounded_rect(2 * R_BATT + 2, 2 * BAY_HALF, 0.5), bottom - 1,
                 LEDGE_Z + 1, axis='z')
    boolean(bay, clip, 'INTERSECT')
    return bay


def make_rib(angle):
    a = math.radians(angle)
    held = R_BORE + RIB_D / 2 - (CLEARANCE + RIB_INTERFERENCE)
    flush = R_BORE + RIB_D / 2
    layers = []
    # Nervuras na borda do vidro; nascem dentro do degrau e afinam no topo.
    for z, r in ((GLASS_Z - 0.3, held), (TOP_Z - 0.6, held), (TOP_Z - 0.2, flush)):
        pts = [(r * math.cos(a) + RIB_D / 2 * math.cos(i * math.tau / 20),
                r * math.sin(a) + RIB_D / 2 * math.sin(i * math.tau / 20)) for i in range(20)]
        layers.append((z, pts))
    return loft('Nervura', layers)


def make_cradle(with_lugs=True, with_floor=True):
    barrel = [(z, R_OUT + d) for z, d in BOTTOM_EDGE]
    if ESTILO and (STYLE_TAPER_DEG or STYLE_TOP_TAPER_DEG):
        zs = [z for z, _ in BOTTOM_EDGE] + [TAPER_TOP]
        barrel = [(z, surface_r(z)) for z in zs]
    if TOP_ROUND:
        # Arco até o topo, tangente à lateral (reta ou inclinada) e ao topo.
        r = TOP_ROUND
        a0 = math.radians(STYLE_TOP_TAPER_DEG) if ESTILO else 0.0
        cz = TOP_Z - r
        cx = surface_r(cz + r * math.sin(a0)) - r * math.cos(a0)
        barrel += [(cz + r * math.sin(a), cx + r * math.cos(a))
                   for a in (a0 + i * (math.pi / 2 - a0) / 10 for i in range(11))]
    else:
        barrel += [(TOP_Z - TOP_BEVEL, surface_r(TOP_Z - TOP_BEVEL)),
                   (TOP_Z, surface_r(TOP_Z) - TOP_BEVEL)]
    cradle = revolve('Berço', barrel)
    if ESTILO and STYLE_KNURL:
        boolean(cradle, knurl_cutter())
    boolean(cradle, battery_bay(FLOOR if with_floor else -1.0))
    # Furo reto do diâmetro do vidro até o fundo: no primeiro berço impresso,
    # a placa só entrou depois de tirar o degrau e afinar a parede de dentro.
    # O conjunto apoia no piso, sobre a bateria e as fendas.
    inner = [
        (FLOOR + BAY_H, R_BORE),
        (TOP_Z - 0.15, R_BORE),
        (TOP_Z, R_BORE + 0.15),                   # entrada chanfrada
        (TOP_Z + 1.0, R_BORE + 1.15),
    ]
    boolean(cradle, revolve('Interior', inner, segments=160))
    # Como na caixa original: a parede de fora (WALL - USB_RELIEF) é inteira;
    # a parte de dentro (USB_RELIEF) forma um anel com um vão de USB_GAP_DEG no
    # lado do USB-C, do topo até USB_SHELF acima do piso. No topo, o degrau
    # tem o mesmo recuo e corre pela borda toda.
    rs = GLASS_TOP_D / 2 + GLASS_TOP_CLEAR   # Degrau do topo = encaixe do vidro.
    if USB_TOP_STEP:
        boolean(cradle, revolve('Degrau do topo', [(TOP_Z - USB_TOP_STEP, rs), (TOP_Z - 0.15, rs),
                                                   (TOP_Z, rs + 0.15), (TOP_Z + 1.0, rs + 1.15)],
                                segments=150))
    half = math.radians(USB_GAP_DEG / 2)
    base = math.radians(USB_ANGLE)
    rg = R_BORE + USB_RELIEF + 0.05
    wedge = [(0.0, 0.0)] + [(rg * math.cos(base - half + 2 * half * k / 24),
                             rg * math.sin(base - half + 2 * half * k / 24)) for k in range(25)]
    if USB_RELIEF > 0:
        boolean(cradle, prism('Vão do USB-C', wedge, FLOOR + BAY_H + USB_SHELF, TOP_Z - USB_TOP_STEP + 0.01, axis='z'))
    for i in range(RIB_COUNT):
        offset = (i + 0.5) * 360 / RIB_COUNT
        if min(offset, 360 - offset) < 25:
            continue  # Sem nervura junto da janela do USB-C.
        sw = (offset - (SWITCH_ANGLE - USB_ANGLE)) % 360
        if min(sw, 360 - sw) < 18:
            continue  # Nem junto do interruptor.
        # +0,7°: evita que a nervura caia sobre um vértice da malha do furo.
        boolean(cradle, make_rib(USB_ANGLE + offset + 0.7), 'UNION')
    if with_lugs:
        for angle in LUG_ANGLES:
            # A fenda atravessa o berço de lado a lado: a ponta entra deslizando
            # pela lateral (3h ou 9h), como no conector do Apple Watch.
            if STRAP_TILT:
                boolean(cradle, channel_cutter(angle, length=2 * R_OUT + 4,
                                               exit_to=CH_FRONT + 0.3))
                boolean(cradle, tilted_exit_cutter(angle))
            else:
                boolean(cradle, channel_cutter(angle, length=2 * R_OUT + 4, exit_to=R_OUT + 2))
            for bump in bumps(angle):
                boolean(cradle, bump, 'UNION')
            # Aletas até a borda, para as paredes externas sobre a saída
            # também terem apoio; ficam 0,3 mm para dentro da superfície.
            for fin in support_fins(angle, R_OUT, R_OUT, clip_r=R_OUT - 0.3,
                                    tilted=bool(STRAP_TILT)):
                if ESTILO and STYLE_TAPER_DEG and not (STRAP_TILT and SUP_OUT):
                    # Segue a lateral inclinada, sempre 0,3 mm para dentro.
                    shell = [(z, surface_r(z) - 0.3) for z in (0.0, 0.55, 1.15, 1.8, TAPER_TOP)]
                    boolean(fin, revolve('Limite das aletas', shell), 'INTERSECT')
                    if not fin.data.polygons:
                        bpy.data.objects.remove(fin, do_unlink=True)
                        continue
                boolean(cradle, fin, 'UNION')
            if BUILTIN_SUPPORT and STRAP_TILT and EXIT_FLAT_ROOF and EDGE_WALL:
                boolean(cradle, edge_wall(angle), 'UNION')
            if BUILTIN_SUPPORT:
                for fin in side_fins(angle):
                    boolean(cradle, fin, 'UNION')
            if ESTILO and STYLE_EXIT_ROUND and not STRAP_TILT:
                boolean(cradle, exit_round_cutter(angle))
    # Janela fechada por cima, como na carcaça original. Cantos de 2,5 mm:
    # a ponte sobre ela fica curta e o furo acompanha a capa do plugue.
    # A base da janela fica USB_SHELF acima do piso: com a janela e o alívio
    # descendo até o piso, sobrava só uma laje fina sobre a saída da pulseira.
    # Como o furo é reto, a parede abaixo da janela não forma degrau por dentro.
    usb_top = LEDGE_Z - USB_TOP_GAP
    usb_bottom = max(usb_top - USB_H, FLOOR + BAY_H + 0.08)
    usb_h = usb_top - usb_bottom
    usb_mid = (usb_top + usb_bottom) / 2
    boolean(cradle, radial_slot('USB-C', USB_W, usb_h, R_BORE - 1, R_OUT + 3,
                                USB_ANGLE, usb_mid, radius=USB_ROUND))
    # Rebaixo raso em volta da janela, acompanhando a curva da parede: a capa
    # do plugue entra nele e o conector encaixa até o fim.
    if USB_PLUG_DEPTH:
        pocket = radial_slot('Rebaixo do USB-C', USB_PLUG_W, USB_PLUG_H, R_BORE, R_OUT + 3,
                             USB_ANGLE, usb_mid, radius=USB_PLUG_H / 2)
        zs = [0.0, 0.55, 1.15, 1.8, TAPER_TOP, TOP_Z]
        boolean(pocket, revolve('Fundo do rebaixo',
                                [(z, surface_r(z) - USB_PLUG_DEPTH) for z in zs]))
        boolean(cradle, pocket)
    grow = 2 * (USB_CHAMFER + 0.6)
    r_face = R_OUT - USB_PLUG_DEPTH
    if USB_CHAMFER:
        boolean(cradle, radial_frustum('Chanfro do USB-C', USB_W, usb_h, USB_W + grow, usb_h + grow,
                                       r_face - USB_CHAMFER, r_face + 0.6, USB_ANGLE,
                                       usb_mid, radius=USB_ROUND + USB_CHAMFER))
    sw_mid = LEDGE_Z - SWITCH_T / 2 + SWITCH_RAISE
    boolean(cradle, radial_slot('Interruptor', SWITCH_W, SWITCH_H, R_BAY - 0.5,
                                R_OUT + 1, SWITCH_ANGLE, sw_mid, radius=1.0))
    if ESTILO and STYLE_ENGRAVE and with_floor:
        boolean(cradle, engraving())
    if with_floor:
        for x, y in BACK_BUTTON_HOLES:
            boolean(cradle, cylinder('Acesso traseiro', 4.5, -1, FLOOR + 1, x, y))
    return cradle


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
    body = revolve('Placa', [(LEDGE_Z, BODY_D / 2),
                             (GLASS_Z - 0.01, BODY_D / 2),
                             (GLASS_Z, GLASS_D / 2),
                             (BODY_TOP - 0.3, GLASS_D / 2),
                             (BODY_TOP, GLASS_D / 2 - 0.4)], segments=96)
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
        # Ponta reta na fenda e pulseira descendo no ângulo da saída.
        fl = CH_Z - CH_INNER_H / 2 + 0.1
        th = math.radians(STRAP_TILT)
        f, n, run = CH_FRONT, 2.7, 16.0
        profile = [(CH_BACK + 0.2, fl), (f, fl),
                   (f + run * math.cos(th), fl - run * math.sin(th)),
                   (f + run * math.cos(th) + n * math.sin(th),
                    fl - run * math.sin(th) + n * math.cos(th)),
                   (f + n * math.sin(th), fl + n * math.cos(th)), (CH_BACK + 0.2, fl + n)]
        strap = prism('Pulseira', profile, -CONN_LEN / 2 + 0.5, CONN_LEN / 2 - 0.5, angle)
        if exploded:
            ra = math.radians(angle)
            strap.location = (14 * math.cos(ra), 14 * math.sin(ra), 0)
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


def make_exit_cap():
    """Tampa solta que fecha a saída em volta da pulseira.

    Em cima, é a antiga rampa do teto, entre o teto reto e a pulseira. Dos
    lados, abas descem até o piso da saída e fecham o vão que sobra onde a
    pulseira afina de CONN_LEN para BAND_W. Imprime com a face do teto na
    mesa e entra pela saída depois da pulseira.
    """
    f, floor, t, hv, y_cut = exit_geometry()
    roof = CH_Z + CH_INNER_H / 2
    h = CAP_H / math.cos(math.radians(STRAP_TILT))

    def under(y):
        return floor + h - (y - f) * t

    roof_c = roof - CAP_TOP_CLEAR
    y_s = f + (roof_c - CAP_MIN_T - floor - h) / -t
    far = R_OUT + 1
    # Todo o vão da saída: do piso (inclinado, depois a mesa) até o teto, mais
    # a fenda, onde braços fecham a entrada lateral além das pontas do conector
    # e ainda o travam de lado.
    c = CAP_SLOT_CLEAR
    gap = [(CH_BACK + c, floor + c), (f, floor + c), (y_cut, EXIT_MIN_FLOOR + c),
           (y_cut + c, EXIT_MIN_FLOOR + c), (y_cut + c, 0.0), (far, 0.0), (far, roof_c),
           (CH_BACK + c, roof_c)]
    cap = prism('Tampa da saída', gap, -R_OUT, R_OUT, 90)
    r_cap = R_OUT - CAP_INSET
    boolean(cap, revolve('Face externa', [(-5.0, r_cap), (TOP_Z, r_cap)]), 'INTERSECT')
    # Menos o espaço da pulseira, que afina do conector até a face externa,
    # com CAP_SIDE_CLEAR de folga. Sob a rampa, só até a face de baixo dela;
    # antes de y_s, a rampa seria fina demais e fica de fora.
    a, b = CONN_LEN / 2 + CAP_SIDE_CLEAR, BAND_W / 2 + CAP_SIDE_CLEAR
    plan = [(-a, CH_BACK - 1), (a, CH_BACK - 1), (a, f), (b, BAND_TAPER_END), (b, far + 1),
            (-b, far + 1), (-b, BAND_TAPER_END), (-a, f)]
    band = prism('Pulseira', plan, -2.0, TOP_Z, 90, axis='z')
    below = [(CH_BACK - 1, -2.0), (far + 1, -2.0), (far + 1, under(far + 1)), (y_s, under(y_s)),
             (y_s, TOP_Z), (CH_BACK - 1, TOP_Z)]
    boolean(band, prism('Sob a rampa', below, -R_OUT - 2, R_OUT + 2, 90), 'INTERSECT')
    boolean(cap, band)
    if FINO:
        # Sem aro, a pulseira ocupa a saída toda: não sobra lugar para os
        # braços laterais ligarem na rampa. Fica só a rampa.
        keep = [(y_s, -2.0), (far + 1, -2.0), (far + 1, TOP_Z), (y_s, TOP_Z)]
        boolean(cap, prism('Só a rampa', keep, -R_OUT - 2, R_OUT + 2, 90), 'INTERSECT')
    # Face do teto para baixo, centrada na mesa.
    cap.data.transform(Matrix.Translation((0, -(CH_BACK + R_OUT) / 2, -roof_c)))
    cap.data.transform(Matrix.Rotation(math.pi, 4, 'Y'))
    return cap


def make_stand():
    """Suporte em C preso por um lado, para dois relógios, já na posição de imprimir.

    Perfil (y, z) no plano da mesa; o comprimento do C fica em z.
    """
    R, T = STAND_R, STAND_T
    cy, cz = R + STAND_RIM, T + STAND_CLEAR + R

    def arc(r, a0, a1, steps=64):
        return [(cy + r * math.cos(math.radians(a0 + (a1 - a0) * i / steps)),
                 cz + r * math.sin(math.radians(a0 + (a1 - a0) * i / steps)))
                for i in range(steps + 1)]

    a0, a1 = STAND_ARC
    c_shape = arc(R, a0, a1) + arc(R - T, a1, a0)
    depth = cy + R + STAND_BASE_FRONT
    base = [(0.0, 0.0), (depth, 0.0), (depth, T), (0.0, T)]
    stand = prism('Suporte', c_shape, 0.0, STAND_W, 90, axis='z')
    boolean(stand, prism('Base', base, 0.0, STAND_W, 90, axis='z'), 'UNION')
    # Parede lateral: disco um pouco maior que o C, descendo até a base.
    rw = R + STAND_RIM
    wall = arc(rw, -90.0, 270.0, steps=96)[:-1]
    disc = prism('Parede', wall, 0.0, T, 90, axis='z')
    post = [(cy - rw, T * 0.5), (cy + rw, T * 0.5), (cy + rw, cz), (cy - rw, cz)]
    boolean(disc, prism('Pé da parede', post, 0.0, T, 90, axis='z'), 'UNION')
    boolean(stand, disc, 'UNION')
    return stand


def clear():
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)


def main():
    global BUILTIN_SUPPORT
    clear()
    print(f'Berço: Ø {2 * R_OUT:.1f} mm (também de ponta a ponta), altura {TOP_Z:.1f} mm, '
          f'bateria até ±{BAY_HALF:.1f} mm', flush=True)
    validate_and_export(make_cradle(), f'berco{SUFFIX}.stl')
    clear()
    validate_and_export(make_exit_cap(), f'tampa-saida{SUFFIX}.stl')
    if not FINO:
        clear()
        validate_and_export(make_stand(), 'suporte-mesa.stl')
    if '--preview' in sys.argv and not FINO:
        # As imagens mostram o berço montado, já sem as aletas de suporte.
        BUILTIN_SUPPORT = False
        for name, mode in (('preview-montado.png', False), ('preview-explodido.png', True),
                           ('preview-lateral.png', 'side'), ('preview-cima.png', 'top'),
                           ('preview-fundo.png', 'bottom')):
            clear()
            render(make_cradle(), name, mode)


if __name__ == '__main__':
    main()
