"""Generate firmware/lilygo_display/ZD8_LILYGO_Display/anime_assets.h for Alcy2.

Sprites: the 15 Gemini poses as 152 x 170 indexed images (tools/alcy2/lcd/gemini_<pose>_lcd.png:
up to 255 colours plus transparent),
each with its own RGB565 palette and run-length coded as (run 1..255, index) pairs; index 0
is transparent.
Fonts: Barlow Bold (SIL OFL, tools/fonts/barlow) at the colour board's sizes, 4-bit coverage,
run-length coded one byte per run: high nibble coverage 0..15, low nibble run length - 1.
Digit fonts are narrowed to 88 % to match the condensed look of the board.

Usage (from the repository root):
  python tools/alcy2/anime_lcd_assets.py            writes firmware/lilygo_display/ZD8_LILYGO_Display/anime_assets.h
  python tools/alcy2/anime_lcd_assets.py --check    fails if anime_assets.h is out of date
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
ART = HERE / 'lcd'
FONT = ROOT / 'tools/fonts/barlow/Barlow-Bold.ttf'
OUT = ROOT / 'firmware/lilygo_display/ZD8_LILYGO_Display/anime_assets.h'

# Order = anime::Mood in firmware/lilygo_display/ZD8_LILYGO_Display/anime_page.h.
POSES = ['01_normal', '02_happy', '03_cheer', '04_okay', '05_ouch', '06_focus', '07_shift',
         '08_worried', '09_pout', '10_cold', '11_lost', '12_sleepy', '13_welcome',
         '14_excited', '16_overload']   # high-RPM poses
ASCII = ''.join(chr(c) for c in range(32, 127))
DIGITS = '0123456789'
# name, pixel size, characters, horizontal scale
FONTS = [
    ('fGear', 132, DIGITS + 'R-', 0.88),
    ('fBig', 38, DIGITS + '-', 0.88),
    ('fMid', 28, DIGITS + '-', 0.88),
    ('fGap', 22, DIGITS + '+-', 0.88),
    ('fCard', 18, DIGITS, 0.88),
    ('fMark', 50, '?!', 1.0),
    ('fZBig', 24, 'Z', 1.0),
    ('fZSmall', 16, 'z', 1.0),
    ('fSay', 14, ASCII, 1.0),
    ('fBadge', 12, 'ABCDEFGHIJKLMNOPQRSTUVWXYZ-', 1.0),
    ('fLabel', 10, ASCII, 1.0),
    ('fTiny', 8, DIGITS, 1.0),
]


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def sprite(path):
    im = Image.open(path).convert('RGBA')
    w, h = im.size
    palette, index, data = [0], {}, []
    for r, g, b, a in im.getdata():
        if a < 128:
            data.append(0)
            continue
        key = rgb565(r, g, b)
        if key not in index:
            index[key] = len(palette)
            palette.append(key)
        data.append(index[key])
    assert len(palette) <= 256, path
    runs, i = [], 0
    while i < len(data):
        j = i
        while j < len(data) and j - i < 255 and data[j] == data[i]:
            j += 1
        runs += [j - i, data[i]]
        i = j
    return w, h, palette, runs


def blink_patch(blink_path, base_path):
    """Extract tight RLE-encoded RGB565 BlinkPatch pre-blended onto the pose's base sprite."""
    bim = Image.open(blink_path).convert('RGBA')
    base = Image.open(base_path).convert('RGBA')
    bbox = bim.getchannel('A').point(lambda a: 255 if a >= 64 else 0).getbbox()
    if not bbox:
        return None
    x0, y0, x1, y1 = bbox
    bw, bh = x1 - x0, y1 - y0
    bcrop = bim.crop(bbox)
    base_crop = base.crop(bbox)
    blended = []
    opaque_rgb = []
    for (r, g, b, a), (br, bg, bb, ba) in zip(bcrop.getdata(), base_crop.getdata()):
        if a < 64:
            blended.append(None)
            continue
        if a < 255 and ba > 0:
            r = (r * a + br * (255 - a) + 127) // 255
            g = (g * a + bg * (255 - a) + 127) // 255
            b = (b * a + bb * (255 - a) + 127) // 255
        blended.append((r, g, b))
        opaque_rgb.append((r, g, b))
    # Map unique RGB565 colors; quantize to 255 if needed
    palette, index, data = [0], {}, []
    keys = [rgb565(*c) if c is not None else None for c in blended]
    uniq = {k for k in keys if k is not None}
    if len(uniq) > 255:
        strip = Image.new('RGB', (len(opaque_rgb), 1))
        strip.putdata(opaque_rgb)
        pal_im = strip.quantize(colors=255, method=Image.Quantize.MEDIANCUT, kmeans=4, dither=Image.Dither.NONE)
        pal_rgb = pal_im.getpalette()[:255 * 3]
        pal_565 = [rgb565(pal_rgb[i], pal_rgb[i + 1], pal_rgb[i + 2]) for i in range(0, len(pal_rgb), 3)]
        q_strip = strip.quantize(palette=pal_im, dither=Image.Dither.NONE)
        q_iter = iter(q_strip.getdata())
        palette = [0] + pal_565
        for c in blended:
            data.append(0 if c is None else next(q_iter) + 1)
    else:
        for k in keys:
            if k is None:
                data.append(0)
                continue
            if k not in index:
                index[k] = len(palette)
                palette.append(k)
            data.append(index[k])
    assert len(palette) <= 256, blink_path
    runs, i = [], 0
    while i < len(data):
        j = i
        while j < len(data) and j - i < 255 and data[j] == data[i]:
            j += 1
        runs += [j - i, data[i]]
        i = j
    return x0, y0, bw, bh, palette, runs


def glyph(font, ch, scale):
    x0, y0, x1, y1 = font.getbbox(ch, anchor='ls')
    adv = font.getlength(ch)
    if x1 <= x0 or y1 <= y0:
        return {'x': 0, 'y': 0, 'w': 0, 'h': 0, 'adv': round(adv * scale), 'runs': []}
    w, h = x1 - x0, y1 - y0
    img = Image.new('L', (w, h), 0)
    ImageDraw.Draw(img).text((-x0, -y0), ch, font=font, fill=255, anchor='ls')
    if scale != 1.0:
        w2 = max(1, round(w * scale))
        img = img.resize((w2, h), Image.LANCZOS)
        w, x0 = w2, round(x0 * scale)
    levels = [min(15, (v * 15 + 127) // 255) for v in img.getdata()]
    runs, i = [], 0
    while i < len(levels):
        j = i
        while j < len(levels) and j - i < 16 and levels[j] == levels[i]:
            j += 1
        runs.append((levels[i] << 4) | (j - i - 1))
        i = j
    return {'x': x0, 'y': y0, 'w': w, 'h': h, 'adv': round(adv * scale), 'runs': runs}


def rows(values, per=24):
    return '\n'.join('  ' + ','.join(str(v) for v in values[k:k + per]) + ',' for k in range(0, len(values), per))


def build():
    out = ['#pragma once', '// Generated by tools/alcy2/anime_lcd_assets.py. Do not edit by hand.',
           '// Alcy2 character art (tools/alcy2/poses, tools/alcy2/lcd).',
           '// Lettering: Barlow Bold, SIL Open Font License 1.1 (tools/fonts/barlow/OFL.txt).',
           '#include <cstdint>', '#ifndef PROGMEM', '#define PROGMEM', '#endif', 'namespace anime_assets {',
           'struct Sprite { uint16_t w, h, colours; const uint16_t* palette; const uint8_t* runs; uint32_t size; };',
           'struct BlinkPatch { uint16_t x, y, w, h, colours; const uint16_t* palette; const uint8_t* runs; uint32_t size; };',
           'struct Glyph { uint16_t code; int16_t x, y; uint8_t w, h, adv; uint32_t offset; };',
           'struct Font { uint8_t size; uint16_t count; const Glyph* glyphs; const uint8_t* data; };']
    sprites = []
    blinks = []
    for k, pose in enumerate(POSES):
        w, h, pal, runs = sprite(ART / f'gemini_{pose}_lcd.png')
        out.append(f'static const uint16_t kPal{k}[{len(pal)}] PROGMEM = {{\n{rows(pal, 16)}\n}};')
        out.append(f'static const uint8_t kRuns{k}[{len(runs)}] PROGMEM = {{\n{rows(runs, 32)}\n}};')
        sprites.append(f'{{{w},{h},{len(pal)},kPal{k},kRuns{k},{len(runs)}}}')
        bp = ART / f'gemini_{pose}_blink.png'
        res = blink_patch(bp, ART / f'gemini_{pose}_lcd.png') if bp.is_file() else None
        if res is None:
            blinks.append('{0,0,0,0,0,nullptr,nullptr,0}')
        else:
            bx, by, bw, bh, bpal, bruns = res
            assert bw <= 64 and bh <= 32, f'{pose} blink {bw}x{bh} exceeds 64x32'
            out.append(f'static const uint16_t kBlinkPal{k}[{len(bpal)}] PROGMEM = {{\n{rows(bpal, 16)}\n}};')
            out.append(f'static const uint8_t kBlinkRuns{k}[{len(bruns)}] PROGMEM = {{\n{rows(bruns, 32)}\n}};')
            blinks.append(f'{{{bx},{by},{bw},{bh},{len(bpal)},kBlinkPal{k},kBlinkRuns{k},{len(bruns)}}}')
    out.append('static const Sprite kSprites[] = {' + ','.join(sprites) + '};')
    out.append('static const BlinkPatch kBlinks[] = {' + ','.join(blinks) + '};')
    for name, size, chars, scale in FONTS:
        font = ImageFont.truetype(str(FONT), size)
        gl, data = [], []
        for ch in chars:
            g = glyph(font, ch, scale)
            gl.append(f'{{{ord(ch)},{g["x"]},{g["y"]},{g["w"]},{g["h"]},{g["adv"]},{len(data)}}}')
            data += g['runs']
        out.append(f'static const uint8_t {name}Data[{max(1, len(data))}] PROGMEM = {{\n{rows(data or [0], 32)}\n}};')
        out.append(f'static const Glyph {name}Glyphs[] = {{' + ','.join(gl) + '};')
        out.append(f'static const Font {name} = {{{size},{len(chars)},{name}Glyphs,{name}Data}};')
    out.append('}  // namespace anime_assets')
    return '\n'.join(out) + '\n'


def main():
    text = build()
    if '--check' in sys.argv:
        if not OUT.is_file() or OUT.read_text(encoding='utf-8') != text:
            raise SystemExit('anime_assets.h is out of date: run python tools/alcy2/anime_lcd_assets.py')
        print('firmware/lilygo_display/ZD8_LILYGO_Display/anime_assets.h is up to date')
        return
    OUT.write_text(text, encoding='utf-8', newline='\n')
    sprite_bytes = sum(t.count(',') for t in text.split('kSprites')[0:1])
    print(f'wrote {OUT.relative_to(ROOT)} ({len(text) // 1024} KB of source, about {sprite_bytes // 1024} KB of data)')


if __name__ == '__main__':
    main()
