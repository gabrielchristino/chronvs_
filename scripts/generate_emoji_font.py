"""Generate the C3 colour emoji: src/c3/emoji_font.c and phone_emoji_aliases.inc.

Usage: python scripts/generate_emoji_font.py <png-dir> <emoji.json>

<png-dir> holds one RGBA PNG per emoji, named by its code point in lower-case
hex (``1f600.png``), as in the Twemoji ``assets/72x72`` folder. The images are
CC-BY 4.0 (Twemoji): keep the attribution printed in the generated file and in
docs/esp32-2424s012c.md. <emoji.json> is ``assets/emoticons/emoji.json`` from
the android-emojify package that Gadgetbridge uses: it names the emoji.

Each emoji is stored twice as LV_IMG_CF_INDEXED_4BIT (a 16-colour palette,
then 4 bits per pixel): a TEXT-pixel glyph drawn inside the text and a
PICKER-pixel image for the keyboard's emoji panel.
"""
import json
from pathlib import Path
import sys
import numpy as np
from PIL import Image, ImageDraw

TEXT, PICKER = 14, 28
ROOT = Path(__file__).resolve().parent.parent

# Panel order until the watch learns which ones are used (c3/emoji_order.c).
# Code points without FE0F; the font draws the variation selector, skin tones
# and ZWJ as zero-width marks. Keep CHRONVS_EMOJI_COUNT equal to this list.
EMOJI = [
    # Faces
    0x1F600, 0x1F602, 0x1F923, 0x1F60A, 0x1F60D, 0x1F970, 0x1F618, 0x1F609,
    0x1F60E, 0x1F60B, 0x1F917, 0x1F929, 0x1F973, 0x1F607, 0x1F605, 0x1F914,
    0x1F610, 0x1F644, 0x1F62C, 0x1F62E, 0x1F972, 0x1F622, 0x1F62D, 0x1F621,
    0x1F631, 0x1F634,
    # More faces
    0x1F603, 0x1F604, 0x1F601, 0x1F606, 0x1F642, 0x1F643, 0x1F61B, 0x1F61C,
    0x1F92A, 0x1F92D, 0x1F92B, 0x1F910, 0x1F928, 0x1F60F, 0x1F612, 0x1F60C,
    0x1F614, 0x1F615, 0x2639, 0x1F633, 0x1F97A, 0x1F624, 0x1F637, 0x1F912,
    0x1F922, 0x1F975, 0x1F976, 0x1F92F, 0x1F913, 0x1F608, 0x1F636, 0x1F92E,
    0x1F971, 0x1F61E,
    # Gestures
    0x1F64F, 0x1F44D, 0x1F44E, 0x1F44F, 0x1F64C, 0x1F44B, 0x1F4AA, 0x1F44C,
    0x270C, 0x1F91D, 0x1F91E, 0x1F91F, 0x1F918, 0x1F919, 0x1F448, 0x1F449,
    0x1F446, 0x1F447, 0x261D, 0x270B, 0x270D, 0x1F440, 0x1F9E0,
    # Hearts and symbols
    0x2764, 0x1F494, 0x1F9E1, 0x1F49B, 0x1F49A, 0x1F499, 0x1F49C, 0x1F5A4,
    0x1F495, 0x1F496, 0x1F498, 0x1F48B, 0x1F525, 0x1F389, 0x2705, 0x274C,
    0x2B50, 0x1F4AF, 0x1F4A2, 0x1F4A5, 0x1F4A6, 0x1F4A4, 0x2757, 0x2753,
    0x26A0, 0x1F6AB, 0x1F31F, 0x2728, 0x26A1, 0x1F38A,
    # People and characters
    0x1F476, 0x1F466, 0x1F467, 0x1F468, 0x1F469, 0x1F474, 0x1F475, 0x1F64B,
    0x1F926, 0x1F937, 0x1F645, 0x1F646, 0x1F481, 0x1F3C3, 0x1F483, 0x1F57A,
    0x1F451, 0x1F47B, 0x1F480, 0x1F916, 0x1F4A9, 0x1F63A, 0x1F648, 0x1F649,
    0x1F64A,
    # Animals
    0x1F42F, 0x1F981, 0x1F98A, 0x1F436, 0x1F431, 0x1F42D, 0x1F430, 0x1F43B,
    0x1F43C, 0x1F42E, 0x1F437, 0x1F438, 0x1F435, 0x1F414, 0x1F427, 0x1F426,
    0x1F986, 0x1F989, 0x1F434, 0x1F984, 0x1F41D, 0x1F98B, 0x1F40C, 0x1F41E,
    0x1F422, 0x1F40D, 0x1F419, 0x1F41F, 0x1F42C, 0x1F433, 0x1F988, 0x1F418,
    0x1F43E,
    # Plants and weather
    0x1F339, 0x1F33B, 0x1F338, 0x1F335, 0x1F384, 0x1F334, 0x1F331, 0x1F340,
    0x1F341, 0x2600, 0x1F319, 0x2601, 0x1F327, 0x1F308, 0x2744, 0x1F30A,
    0x1F30D,
    # Food and drinks
    0x2615, 0x1F37A, 0x1F382, 0x1F354, 0x1F34E, 0x1F34C, 0x1F349, 0x1F347,
    0x1F353, 0x1F352, 0x1F34D, 0x1F96D, 0x1F351, 0x1F34B, 0x1F951, 0x1F345,
    0x1F336, 0x1F955, 0x1F954, 0x1F35E, 0x1F9C0, 0x1F95A, 0x1F953, 0x1F969,
    0x1F357, 0x1F35F, 0x1F355, 0x1F32D, 0x1F96A, 0x1F32E, 0x1F957, 0x1F35D,
    0x1F35C, 0x1F363, 0x1F35A, 0x1F37F, 0x1F366, 0x1F369, 0x1F36A, 0x1F370,
    0x1F36B, 0x1F36C, 0x1F375, 0x1F964, 0x1F37B, 0x1F942, 0x1F377, 0x1F378,
    0x1F379,
    # Objects, music, games
    0x1F4F7, 0x1F4F1, 0x1F4BB, 0x231A, 0x23F0, 0x1F4C5, 0x1F4DD, 0x1F4DA,
    0x1F4CC, 0x1F4CD, 0x1F512, 0x1F511, 0x1F514, 0x1F515, 0x1F381, 0x1F388,
    0x1F3C6, 0x1F3B5, 0x1F3B6, 0x1F3A4, 0x1F3B8, 0x1F3AE, 0x1F3B2, 0x1F3AC,
    0x1F3A8, 0x1F3A7, 0x26BD, 0x1F3C0, 0x1F3D0, 0x1F3BE,
    # Transport and places
    0x1F697, 0x1F695, 0x1F68C, 0x1F6B2, 0x1F3CD, 0x1F686, 0x2708, 0x1F680,
    0x1F6A2, 0x26FD, 0x1F3E0, 0x1F3E2, 0x1F3E5, 0x1F3EB, 0x1F3D6, 0x26F0,
    0x1F3D5,
    # Tools, home, health
    0x1F4A1, 0x1F527, 0x1F528, 0x1F4B0, 0x1F4B3, 0x1F6D2, 0x2702, 0x1F48A,
    0x1FA7A, 0x1F9F9, 0x1F6CF, 0x1F6BF, 0x1F5D1, 0x1F3A9, 0x1F453,
    # Signs
    0x2795, 0x2796, 0x2714, 0x267B, 0x1F534, 0x1F7E2, 0x1F535, 0x1F7E1,
    0x2B1B,
]

# Dark grey signs that vanish on the watch's dark green: drawn in the text colour.
LIGHT = {0x2795, 0x2796, 0x2714}

# Gemoji spellings that other senders use, besides the names in emoji.json.
EXTRA_ALIASES = {
    'rofl': 0x1F923, 'smiling_face_with_three_hearts': 0x1F970, 'smiling_face_with_hearts': 0x1F970,
    'hugs': 0x1F917, 'star_struck': 0x1F929, 'grinning_face_with_star_eyes': 0x1F929,
    'partying_face': 0x1F973, 'eye_roll': 0x1F644, 'roll_eyes': 0x1F644, 'smiling_face_with_tear': 0x1F972,
    'pout': 0x1F621, 'thumbsup': 0x1F44D, 'thumbsdown': 0x1F44E, 'handshake': 0x1F91D, 'lion': 0x1F981,
}


def palette_image(image):
    """16 colours by k-means on premultiplied RGBA; entry 0 is transparent."""
    px = np.frombuffer(image.tobytes(), np.uint8).reshape(-1, 4).astype(float)
    pre = np.concatenate([px[:, :3] * px[:, 3:] / 255, px[:, 3:]], axis=1)
    seen = pre[px[:, 3] >= 4]
    unique = np.unique(seen, axis=0)
    rng = np.random.default_rng(1)
    best, best_error = None, None
    for _ in range(1 if len(unique) <= 15 else 6):
        if len(unique) <= 15:
            centers = unique
        else:
            centers = seen[rng.integers(len(seen))][None]
            while len(centers) < 15:
                d = ((seen[:, None] - centers) ** 2).sum(2).min(1)
                centers = np.vstack([centers, seen[rng.choice(len(seen), p=d / d.sum())]])
            for _ in range(25):
                near = ((seen[:, None] - centers) ** 2).sum(2).argmin(1)
                centers = np.array([seen[near == k].mean(0) if (near == k).any() else centers[k]
                                    for k in range(len(centers))])
        error = ((seen[:, None] - centers) ** 2).sum(2).min(1).sum()
        if best is None or error < best_error:
            best, best_error = centers, error
    centers = np.vstack([np.zeros(4), best])
    index = ((pre[:, None] - centers) ** 2).sum(2).argmin(1)
    out = []
    for r, g, b, a in np.vstack([centers, np.zeros((16 - len(centers), 4))]):
        # lv_color32_t: blue, green, red, alpha.
        out += [min(255, round(v * 255 / a)) if a else 0 for v in (b, g, r)] + [round(a)]
    rows = index.reshape(image.height, image.width)
    for row in rows:
        out += [int(row[x]) << 4 | int(row[x + 1]) for x in range(0, image.width, 2)]
    return out


def scaled(image, size):
    # Resize with premultiplied alpha so edges do not darken.
    return image.convert('RGBa').resize((size, size), Image.LANCZOS).convert('RGBA')


def original(source, code):
    image = Image.open(source / f'{code:x}.png').convert('RGBA')
    if code in LIGHT:
        light = Image.new('RGBA', image.size, (0xF2, 0xF2, 0xE9, 255))
        light.putalpha(image.getchannel('A'))
        return light
    return image


def generic(size):
    # Any other emoji: a dim rounded outline, so text keeps its rhythm.
    image = Image.new('RGBA', (size * 4, size * 4), (0, 0, 0, 0))
    ImageDraw.Draw(image).rounded_rectangle(
        (size // 2, size // 2, size * 4 - size // 2 - 1, size * 4 - size // 2 - 1),
        radius=size, outline=(150, 170, 160, 255), width=max(4, size // 2))
    return scaled(image, size)


def table(name, size, images):
    data_size = 64 + size * size // 2
    # LVGL reads the palette as lv_color32_t: each image starts on 4 bytes.
    lines = [f'static const struct {{ _Alignas(4) uint8_t px[{data_size}]; }} {name}_data[] = {{']
    for image in images:
        data = palette_image(image)
        assert len(data) == data_size
        lines.append('    {{')
        lines += ['    ' + ','.join(str(v) for v in data[i:i + 32]) + ',' for i in range(0, data_size, 32)]
        lines.append('    }},')
    lines += ['};', f'static const lv_img_dsc_t {name}_images[] = {{']
    lines += [f'    IMAGE({name}_data, {i}, {size}),' for i in range(len(images))]
    lines.append('};')
    return lines


def write_aliases(names):
    # Gadgetbridge sends aliases[0], also for the man/woman forms (code, ZWJ,
    # sign), which the watch draws as the plain emoji.
    found = dict(EXTRA_ALIASES)
    for entry in names:
        code, *rest = [ord(c) for c in entry['emoji'] if ord(c) != 0xFE0F]
        if code in EMOJI and rest in ([], [0x200D, 0x2640], [0x200D, 0x2642]):
            for alias in entry['aliases'] if not rest else entry['aliases'][:1]:
                found.setdefault(alias, code)
    unnamed = [f'{c:X}' for c in EMOJI if c not in found.values()]
    print('Emoji without a name:', unnamed or 'none')
    lines = ['/* Generated by scripts/generate_emoji_font.py from android-emojify 1.9.7. */']
    lines += [f'{{"{alias}", 0x{code:X}}},' for alias, code in sorted(found.items())]
    (ROOT / 'src/c3/phone_emoji_aliases.inc').write_text('\n'.join(lines) + '\n', newline='\n')
    print('Longest name:', max(map(len, found)), 'names:', len(found))


def main():
    source = Path(sys.argv[1])
    assert len(set(EMOJI)) == len(EMOJI)
    originals = [original(source, code) for code in EMOJI]
    parts = ['/* Generated by scripts/generate_emoji_font.py. Emoji graphics: Twemoji,',
             ' * Copyright 2019 Twitter, Inc and other contributors (jdecked/twemoji),',
             ' * CC-BY 4.0, https://creativecommons.org/licenses/by/4.0/. Changed: scaled,',
             ' * reduced to 16 colours, dark signs drawn light. */',
             '#include "c3/emoji_font.h"', '',
             '#define IMAGE(table, i, size) {.header = {.cf = LV_IMG_CF_INDEXED_4BIT, .w = size, .h = size}, \\',
             '                               .data_size = sizeof(table[0].px), .data = table[i].px}', '']
    # The outline for other emoji comes after the set.
    parts += table('text', TEXT, [scaled(i, TEXT) for i in originals] + [generic(TEXT)])
    parts += table('picker', PICKER, [scaled(i, PICKER) for i in originals])
    parts.append('static const uint32_t codes[] = {')
    parts += ['    ' + ', '.join(f'0x{c:X}' for c in EMOJI[i:i + 10]) + ',' for i in range(0, len(EMOJI), 10)]
    parts += ['};', '/* Indexes of codes[], by ascending code point. */', 'static const uint16_t by_code[] = {']
    order = sorted(range(len(EMOJI)), key=EMOJI.__getitem__)
    parts += ['    ' + ', '.join(map(str, order[i:i + 20])) + ',' for i in range(0, len(order), 20)]
    parts.append('};')
    parts.append(f'''
_Static_assert(sizeof(codes) / sizeof(codes[0]) == CHRONVS_EMOJI_COUNT, "emoji table");
/* Zero-width marks inside emoji sequences: VS16, ZWJ, keycap, skin tones. */
static bool zero_width(uint32_t code) {{
    return code == 0xFE0F || code == 0x200D || code == 0x20E3 || (code >= 0x1F3FB && code <= 0x1F3FF);
}}

static bool pictographic(uint32_t code) {{
    return (code >= 0x1F000 && code <= 0x1FAFF) || (code >= 0x2600 && code <= 0x27BF) ||
           code == 0x2B50 || code == 0x2B55 || code == 0x2B06 || code == 0x2B07 || code == 0x2B05 ||
           code == 0x2B1B || code == 0x2B1C || code == 0x2934 || code == 0x2935 || code == 0x3030;
}}

int chronvs_emoji_index(uint32_t code) {{
    int low = 0, high = CHRONVS_EMOJI_COUNT - 1;
    while (low <= high) {{
        const int middle = (low + high) / 2;
        const uint32_t found = codes[by_code[middle]];
        if (found == code) return by_code[middle];
        if (found < code) low = middle + 1;
        else high = middle - 1;
    }}
    return -1;
}}

static const lv_img_dsc_t *text_image(uint32_t code) {{
    if (code < 0x2000) return NULL; /* Every plain letter asks this first. */
    const int index = chronvs_emoji_index(code);
    if (index >= 0) return &text_images[index];
    return pictographic(code) ? &text_images[CHRONVS_EMOJI_COUNT] : NULL;
}}

static bool describe(const lv_font_t *font, lv_font_glyph_dsc_t *out, uint32_t code, uint32_t next) {{
    (void)font; (void)next;
    if (zero_width(code)) {{
        *out = (lv_font_glyph_dsc_t){{ .adv_w = 0, .box_w = 0, .box_h = 0, .bpp = 1 }};
        return true;
    }}
    if (!text_image(code)) return false;
    /* LV_IMGFONT_BPP makes the renderer draw get_bitmap()'s result as an image. */
    *out = (lv_font_glyph_dsc_t){{ .adv_w = {TEXT + 1}, .box_w = {TEXT}, .box_h = {TEXT},
        .ofs_x = 0, .ofs_y = -2, .bpp = LV_IMGFONT_BPP }};
    return true;
}}

static const uint8_t *get_bitmap(const lv_font_t *font, uint32_t code) {{
    (void)font;
    return (const uint8_t *)text_image(code);
}}

const lv_font_t chronvs_emoji_font = {{
    .get_glyph_dsc = describe, .get_glyph_bitmap = get_bitmap,
    .line_height = 16, .base_line = 3, .fallback = &lv_font_montserrat_12
}};

uint32_t chronvs_emoji_code(unsigned index) {{
    return index < CHRONVS_EMOJI_COUNT ? codes[index] : 0;
}}

const lv_img_dsc_t *chronvs_emoji_picker_image(unsigned index) {{
    return index < CHRONVS_EMOJI_COUNT ? &picker_images[index] : NULL;
}}''')
    (ROOT / 'src/c3/emoji_font.c').write_text('\n'.join(parts) + '\n', newline='\n')
    write_aliases(json.loads(Path(sys.argv[2]).read_text(encoding='utf-8')))


if __name__ == '__main__':
    main()
