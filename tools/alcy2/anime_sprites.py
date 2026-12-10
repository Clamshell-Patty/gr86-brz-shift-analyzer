"""Cut the anime-gauge pose images down to the LILYGO character slot (124 x 170).

For each pose (a transparent PNG wins over a JPEG of the same name): find the top of
the head and its horizontal centre (from the alpha channel, or the background colour
taken from the corners), crop a fixed-size box around it (the same box
size for every image of a set, so the head stays put when poses swap), scale to
124 x 170, put a transparent sprite on the gauge's dark gradient, and save three
versions: full colour, 256 colours and 16 colours (the 16-colour one is what a 4-bit
firmware sprite would look like). Transparent sources also get <name>_alpha.png.

Usage (from the repository root):
  python tools/alcy2/anime_sprites.py tools/alcy2/poses
Writes <folder>/lcd/<set>_<pose>_{full,256,16}.png and prints the sizes.
Not firmware; a preview step for tools/alcy2/anime-gauge.html.
"""
import json
import struct
import sys
import zlib
from pathlib import Path

import numpy as np
from PIL import Image

W, H = 124, 170
WIDE_W = 152   # the LCD sprite runs on behind the gauge to where the source image ends
# Per set: crop box height as a fraction of the image height, where the head top sits in
# the box (fraction of box height) and a sideways shift of the box (fraction of box width,
# + moves it right). Tuned by eye on the contact sheets.
SETS = {
    'gpt': {'box_h': 0.80, 'head_top': 0.035, 'x_bias': 0.0},
    # Frame crop: keep hands, hair ribbons and bow inside the box, with a little room above
    # the head; x_bias 'body' centres the box on the reference pose's tie knot (see body_centre).
    'gemini': {'box_h': 0.715, 'head_top': 0.02, 'x_bias': 'body'},
}
# Background a transparent sprite's soft edge is blended onto before colour reduction: a
# neutral charcoal, so the edge suits any dark scheme (the gauge draws its own background).
BG_TOP, BG_BOTTOM = (0x2a, 0x28, 0x30), (0x0e, 0x0e, 0x12)


def gradient():
    g = Image.new('RGB', (W, H))
    for y in range(H):
        f = y / (H - 1)
        g.paste(tuple(round(BG_TOP[i] + (BG_BOTTOM[i] - BG_TOP[i]) * f) for i in range(3)), (0, y, W, y + 1))
    return g


def sources(folder):
    """One file per set and pose; a transparent PNG wins over a JPEG of the same name."""
    best = {}
    for path in sorted(folder.iterdir()):
        if path.suffix.lower() not in ('.png', '.jpg', '.jpeg') or '_' not in path.stem:
            continue
        if path.stem not in best or path.suffix.lower() == '.png':
            best[path.stem] = path
    return [best[k] for k in sorted(best)]


def background(im):
    px = im.load()
    w, h = im.size
    samples = [px[x, y] for (cx, cy) in ((0, 0), (w - 24, 0)) for x in range(cx, cx + 24) for y in range(cy, cy + 24)]
    return tuple(sorted(c[i] for c in samples)[len(samples) // 2] for i in range(3))


def head_anchor(im, bg, tol=40):
    """Top row of the head and the centre x of the crown (first 6 % of the image below it).
    For a transparent image the alpha channel decides what is foreground."""
    small = im.resize((im.width // 4, im.height // 4))
    px = small.load()
    w, h = small.size
    if im.mode == 'RGBA':
        fg = lambda c: c[3] > 128
    else:
        fg = lambda c: sum(abs(c[i] - bg[i]) for i in range(3)) > tol
    top = next(y for y in range(h) if sum(fg(px[x, y]) for x in range(w)) > w * 0.02)
    xs = [x for y in range(top, min(h, top + int(h * 0.06))) for x in range(w) if fg(px[x, y])]
    return top * 4, (sum(xs) / len(xs)) * 4


def head_gray(im):
    """Edge-ish grayscale of the head region (top 55 %), at quarter size, mean removed."""
    g = np.asarray(im.convert('L').resize((im.width // 4, im.height // 4)), dtype=np.float32)
    g = g[: int(g.shape[0] * 0.55)]
    gy, gx = np.gradient(g)
    e = np.hypot(gx, gy)
    return e - e.mean()


def shift_to(ref, img):
    """Translation (dx, dy) in full-size pixels that moves img's head onto ref's (phase correlation)."""
    h = min(ref.shape[0], img.shape[0]); w = min(ref.shape[1], img.shape[1])
    a, b = ref[:h, :w], img[:h, :w]
    win = np.outer(np.hanning(h), np.hanning(w))
    F = np.fft.fft2(a * win) * np.conj(np.fft.fft2(b * win))
    r = np.fft.ifft2(F / (np.abs(F) + 1e-6)).real
    dy, dx = np.unravel_index(np.argmax(r), r.shape)
    if dy > h // 2: dy -= h
    if dx > w // 2: dx -= w
    return dx * 4, dy * 4


def body_centre(im):
    """x of the middle of her body: the mean x of the yellow tie knot (rows 62-70 %, middle
    40 % of the width). Her hair bow sticks out to one side, so the head is not the centre."""
    a = np.asarray(im.convert('RGBA')).astype(int)
    h, w = a.shape[:2]
    band = a[int(h * 0.62):int(h * 0.70), int(w * 0.3):int(w * 0.7)]
    r, g, b, al = (band[..., i] for i in range(4))
    ys, xs = np.nonzero((al > 128) & (r > 180) & (g > 130) & (b < 90))
    return w * 0.3 + xs.mean()


def centre_offset(sprite_alpha, rows=80, coverage=0.4):
    """Sprite pixels to move the content right so the gaps left and right of the head and
    bow are equal. Measured over the top rows; a column counts when at least `coverage` of
    those rows are opaque there, so single stray strands do not count."""
    a = np.asarray(sprite_alpha)[:rows] >= 128
    cols = np.where(a.sum(0) >= rows * coverage)[0]
    left, right = cols.min(), W - 1 - cols.max()
    return (right - left) / 2


def main(folder):
    folder = Path(folder)
    out = folder / 'lcd'
    out.mkdir(exist_ok=True)
    for old in out.glob('*.png'):
        old.unlink()
    report = {}
    refs = {}
    bg_grad = gradient()
    for path in sources(folder):
        set_name, pose = path.stem.split('_', 1)
        cfg = SETS[set_name]
        src = Image.open(path)
        alpha = src.mode in ('RGBA', 'LA') or 'transparency' in src.info
        im = src.convert('RGBA' if alpha else 'RGB')
        bg = (128, 128, 128) if alpha else background(im)
        flat = Image.alpha_composite(Image.new('RGBA', im.size, bg + (255,)), im).convert('RGB') if alpha else im
        # The first image of a set (01_normal) is the reference: its crown sets the box, every
        # other pose is matched to it so the head stays in place when poses swap.
        if set_name not in refs:
            refs[set_name] = (head_anchor(im, bg), head_gray(flat))
        (rtop, rcx), rgray = refs[set_name]
        dx, dy = shift_to(rgray, head_gray(flat))
        top, cx = rtop - dy, rcx - dx
        # Pad (transparent, or the background colour) so a box past the edge is not black.
        pad = int(im.height * 0.2)
        canvas = Image.new(im.mode, (im.width + 2 * pad, im.height + 2 * pad), (0, 0, 0, 0) if alpha else bg)
        canvas.paste(im, (pad, pad))
        bh = im.height * cfg['box_h']
        bw = bh * W / H
        y0 = top + pad - bh * cfg['head_top']
        x0 = cx + pad - bw / 2
        if cfg['x_bias'] == 'body':
            if 'body_x' not in refs:
                refs['body_x'] = {}
            if set_name not in refs['body_x']:
                refs['body_x'][set_name] = body_centre(im) - cx   # from the reference pose
            x0 += refs['body_x'][set_name]
        elif cfg['x_bias'] == 'auto':
            if 'auto_x' not in refs:
                refs['auto_x'] = {}
            if set_name not in refs['auto_x']:
                probe = canvas.crop((round(x0), round(y0), round(x0 + bw), round(y0 + bh)))
                move = centre_offset(probe.getchannel('A').resize((W, H), Image.LANCZOS))
                refs['auto_x'][set_name] = -move * bw / W
            x0 += refs['auto_x'][set_name]
        else:
            x0 += bw * cfg['x_bias']
        crop = canvas.crop((round(x0), round(y0), round(x0 + bw), round(y0 + bh)))
        name = f'{set_name}_{pose}'
        if alpha:
            # Resize premultiplied so the edges do not pick up the colour of transparent pixels.
            small = crop.convert('RGBa').resize((W, H), Image.LANCZOS).convert('RGBA')
            small.save(out / f'{name}_alpha.png')
            full = Image.alpha_composite(bg_grad.convert('RGBA'), small).convert('RGB')
        else:
            full = crop.resize((W, H), Image.LANCZOS)
        full.save(out / f'{name}_full.png')
        sizes = {}
        for n in (256, 16):
            # Median cut refined by k-means keeps the small saturated areas (eyes, ribbons);
            # plain median cut spends the 16 colours on the large grey and white areas.
            if alpha:
                # Firmware layout: n-1 colours for the character, one index transparent (the
                # gauge draws its own background there). The palette comes from her pixels only.
                mask = small.getchannel('A').point(lambda a: 255 if a >= 128 else 0)
                body = [p for p, m in zip(full.getdata(), mask.getdata()) if m]
                strip = Image.new('RGB', (len(body), 1)); strip.putdata(body)
                pal = strip.quantize(colors=n - 1, method=Image.Quantize.MEDIANCUT, kmeans=4, dither=Image.Dither.NONE)
                q = full.quantize(palette=pal, dither=Image.Dither.NONE)
                # Saved with the transparent index as real transparency, so the mock-up can put
                # any scheme's background behind her.
                sprite = q.convert('RGBA'); sprite.putalpha(mask)
                sprite.save(out / f'{name}_{n}.png')
            else:
                q = full.quantize(colors=n, method=Image.Quantize.MEDIANCUT, kmeans=4, dither=Image.Dither.NONE)
                q.save(out / f'{name}_{n}.png')
            bits = 8 if n == 256 else 4
            raw = W * H * bits // 8 + n * 2
            sizes[n] = {'raw': raw, 'zlib': len(zlib.compress(q.tobytes(), 9)) + n * 2}
        if alpha:
            # LCD sprite: same scale and position, but as wide as the source reaches to the right, so her hair
            # carries on behind the gauge. 256 colours (255 + transparent), hard alpha at 50 %.
            wide_w = WIDE_W
            wcrop = canvas.crop((round(x0), round(y0), round(x0 + bw * wide_w / W), round(y0 + bh)))
            wsmall = wcrop.convert('RGBa').resize((wide_w, H), Image.LANCZOS).convert('RGBA')
            wgrad = Image.new('RGB', (wide_w, H)); wgrad.paste(bg_grad.resize((wide_w, H)))
            wfull = Image.alpha_composite(wgrad.convert('RGBA'), wsmall).convert('RGB')
            wmask = wsmall.getchannel('A').point(lambda a: 255 if a >= 128 else 0)
            body = [p for p, m in zip(wfull.getdata(), wmask.getdata()) if m]
            strip = Image.new('RGB', (len(body), 1)); strip.putdata(body)
            pal = strip.quantize(colors=255, method=Image.Quantize.MEDIANCUT, kmeans=4, dither=Image.Dither.NONE)
            wq = wfull.quantize(palette=pal, dither=Image.Dither.NONE).convert('RGBA'); wq.putalpha(wmask)
            wq.save(out / f'{name}_lcd.png')
        report[name] = {'source': path.name, 'shift': [int(dx), int(dy)], 'bytes': sizes}
        print(f'{name:22s} {path.suffix:5s} shift=({int(dx):4d},{int(dy):4d})  16c {sizes[16]["raw"]}/{sizes[16]["zlib"]} B  256c {sizes[256]["raw"]}/{sizes[256]["zlib"]} B')
    (out / 'report.json').write_text(json.dumps(report, indent=1))
    if (folder / 'seethrough/alcy2_puzzle_blink.psd').is_file():
        extract_blinks(folder)


def _unpack_packbits(data, h, w):
    """Decode one PackBits-compressed PSD channel (2-byte big-endian row lengths + RLE)."""
    row_lens = struct.unpack(f'>{h}H', data[:2 * h])
    off = 2 * h
    out = bytearray(h * w)
    for y, rlen in enumerate(row_lens):
        end = off + rlen
        dst = y * w
        while off < end:
            n = data[off]
            off += 1
            if n < 128:
                cnt = n + 1
                out[dst:dst + cnt] = data[off:off + cnt]
                off += cnt
                dst += cnt
            elif n > 128:
                cnt = 257 - n
                out[dst:dst + cnt] = bytes([data[off]]) * cnt
                off += 1
                dst += cnt
    return np.frombuffer(out, dtype=np.uint8).reshape(h, w)


def extract_blinks(folder):
    """Extract per-pose '<pose> blink (src)' layers from seethrough/alcy2_puzzle_blink.psd
    and crop them to 152 x 170 transparent RGBA PNGs aligned with gemini_<pose>_lcd.png."""
    folder = Path(folder)
    psd_path = folder / 'seethrough/alcy2_puzzle_blink.psd'
    ref_path = folder / 'gemini_01_normal.png'
    out = folder / 'lcd'
    out.mkdir(exist_ok=True)
    im = Image.open(ref_path).convert('RGBA')
    rtop, rcx = head_anchor(im, (128, 128, 128))
    cfg = SETS['gemini']
    pad = int(im.height * 0.2)
    bh = im.height * cfg['box_h']
    bw = bh * W / H
    y0 = rtop + pad - bh * cfg['head_top']
    x0 = rcx + pad - bw / 2 + (body_centre(im) - rcx)
    wide_box = (round(x0), round(y0), round(x0 + bw * WIDE_W / W), round(y0 + bh))

    with psd_path.open('rb') as f:
        sig, ver, _, ch, psd_h, psd_w, depth, mode = struct.unpack('>4sH6sHIIHH', f.read(26))
        assert sig == b'8BPS' and psd_w == 1280 and psd_h == 1280, (sig, psd_w, psd_h)
        s = im.height / psd_h
        x_off = (psd_w - im.width / s) / 2.0
        f.seek(struct.unpack('>I', f.read(4))[0], 1)
        f.seek(struct.unpack('>I', f.read(4))[0], 1)
        f.seek(8, 1)
        layer_count = abs(struct.unpack('>h', f.read(2))[0])
        layers = []
        for _ in range(layer_count):
            top, left, bottom, right, nch = struct.unpack('>iiiiH', f.read(18))
            ch_info = [struct.unpack('>hI', f.read(6)) for _ in range(nch)]
            _, _, _, _, _, _, extra_len = struct.unpack('>4s4sBBBBI', f.read(16))
            end_extra = f.tell() + extra_len
            f.seek(struct.unpack('>I', f.read(4))[0], 1)
            f.seek(struct.unpack('>I', f.read(4))[0], 1)
            nlen = f.read(1)[0]
            name = f.read(nlen).decode('latin1', 'replace')
            f.seek(end_extra)
            layers.append((name, (left, top, right, bottom), ch_info))
        count = 0
        for name, (l, t, r, b), ch_info in layers:
            lw, lh = r - l, b - t
            want = name.endswith(' blink (src)')
            ch_data = {}
            for cid, clen in ch_info:
                raw = f.read(clen)
                if want and cid in (-1, 0, 1, 2):
                    assert struct.unpack('>H', raw[:2])[0] == 1, name
                    ch_data[cid] = _unpack_packbits(raw[2:], lh, lw)
            if not want:
                continue
            pose = name[:-len(' blink (src)')]
            rgba = np.stack([ch_data[0], ch_data[1], ch_data[2], ch_data[-1]], axis=-1)
            patch = Image.fromarray(rgba, 'RGBA')
            scaled = patch.convert('RGBa').resize((round(lw * s), round(lh * s)), Image.LANCZOS).convert('RGBA')
            canvas = Image.new('RGBA', (im.width + 2 * pad, im.height + 2 * pad), (0, 0, 0, 0))
            canvas.paste(scaled, (round((l - x_off) * s) + pad, round(t * s) + pad))
            crop = canvas.crop(wide_box)
            lcd_blink = crop.convert('RGBa').resize((WIDE_W, H), Image.LANCZOS).convert('RGBA')
            lcd_blink.save(out / f'gemini_{pose}_blink.png')
            count += 1
    print(f'extracted {count} blink patches to {out}')


def standalone(lcd_dir, page, out):
    """Copy the preview page with every sprite embedded as a data URL, so it opens on its own."""
    import base64
    data = {f.name: 'data:image/png;base64,' + base64.b64encode(f.read_bytes()).decode()
            for f in sorted(Path(lcd_dir).glob('*.png'))
            if not (f.name.endswith('_full.png') and (Path(lcd_dir) / f.name.replace('_full', '_alpha')).exists())}
    html = Path(page).read_text(encoding='utf-8')
    marker = 'const ART_DATA = null;'
    assert marker in html
    html = html.replace(marker, 'const ART_DATA = ' + json.dumps(data) + ';')
    Path(out).parent.mkdir(parents=True, exist_ok=True)
    Path(out).write_text(html, encoding='utf-8')
    print(f'standalone: {out} ({len(data)} sprites, {len(html) // 1024} KB)')


if __name__ == '__main__':
    # python tools/alcy2/anime_sprites.py <folder> [--standalone <page.html> <out.html>]
    main(sys.argv[1])
    if len(sys.argv) == 5 and sys.argv[2] == '--standalone':
        standalone(Path(sys.argv[1]) / 'lcd', sys.argv[3], sys.argv[4])
