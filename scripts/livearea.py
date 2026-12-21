import os, sys
import numpy as np
from PIL import Image, ImageFilter
GAME, RACE, OUT = sys.argv[1:4]


def regions(mask):
    h, w = mask.shape; lab = np.zeros((h, w), int); sizes = [0]
    for y, x in zip(*np.where(mask)):
        if lab[y, x]: continue
        n = len(sizes); todo = [(y, x)]; lab[y, x] = n; size = 0
        while todo:
            a, b = todo.pop(); size += 1
            for p, q in ((a + 1, b), (a - 1, b), (a, b + 1), (a, b - 1)):
                if 0 <= p < h and 0 <= q < w and mask[p, q] and not lab[p, q]: lab[p, q] = n; todo.append((p, q))
        sizes.append(size)
    return lab, sizes


def cut(im, colour, hole):
    a = np.asarray(im.convert('RGB')).astype(float); lab, sizes = regions(a.max(2) - a.min(2) < colour)
    edge = set(lab[0]) | set(lab[-1]) | set(lab[:, 0]) | set(lab[:, -1])
    out = np.isin(lab, [n for n in range(1, len(sizes)) if n in edge or sizes[n] > hole])
    near = out.copy(); near[1:] |= out[:-1]; near[:-1] |= out[1:]; near[:, 1:] |= out[:, :-1]; near[:, :-1] |= out[:, 1:]
    part = np.clip(1 - a.min(2) / 255, 0.02, 1)
    rim = near & ~out; a[rim] = np.clip((a[rim] - 255 * (1 - part[rim, None])) / part[rim, None], 0, 255)
    alpha = np.where(out, 0, np.where(rim, part, 1)); a[out] = 0
    rgb = Image.fromarray(a.round().astype('uint8')); m = Image.fromarray((alpha * 255).round().astype('uint8')); w = np.asarray(m.filter(ImageFilter.BoxBlur(2))).astype(float)[..., None] / 255
    soft = np.asarray(Image.fromarray((a * alpha[..., None]).round().astype('uint8')).filter(ImageFilter.BoxBlur(2))).astype(float) / np.maximum(w, 1e-3)
    rgb = np.where(out[..., None], np.clip(soft, 0, 255), np.asarray(rgb))
    return Image.fromarray(np.dstack([rgb, alpha * 255]).round().astype('uint8'), 'RGBA')


def scaled(im, width):
    im = im.crop(im.getchannel('A').getbbox())
    return im.resize((width, round(im.height * width / im.width)), Image.LANCZOS)


def put(page, im, x, y, plate=0, shadow=0):
    big = Image.new('L', page.size); big.paste(im.getchannel('A'), (x, y))
    rim = big
    if plate:
        rim = big.point(lambda v: 255 if v > 100 else 0).filter(ImageFilter.GaussianBlur(plate)).point(lambda v: min(255, max(0, (v - 12) * 8)))
    if shadow:
        dark = Image.new('L', page.size); dark.paste(rim, (shadow, shadow)); dark = dark.filter(ImageFilter.GaussianBlur(shadow)).point(lambda v: v * 6 // 10)
        page.paste((0, 0, 0), (0, 0), dark)
    if plate: page.paste((255, 255, 255), (0, 0), rim)
    page.paste(im, (x, y), im)


def stripes(width, height):
    foot = Image.open(os.path.join(GAME, 'menu/hotchix.jpg')).convert('RGB'); a = np.asarray(foot).astype(int)[128:, 8:40].mean(1)
    rows = np.where(a.min(1) < 200)[0]; band = a[max(0, rows[0] - 1):rows[-1] + 2]
    return Image.fromarray(band.round().astype('uint8')[:, None]).resize((1, height), Image.LANCZOS).resize((width, height))


def foot(page, width):
    w, h = page.size; page.paste((255, 255, 255), (0, h - 58, w, h)); page.paste(stripes(w, 42), (0, h - 50))
    e = scaled(emblem, width); put(page, e, w - width - 16, h - e.height - 4, 0, 2)


def save(im, name, size):
    assert im.size == size, (name, im.size)
    path = os.path.join(OUT, name); os.makedirs(os.path.dirname(path) or '.', exist_ok=True)
    im = im.convert('RGB'); im.quantize(palette=im.quantize(256, kmeans=3), dither=Image.FLOYDSTEINBERG).save(path, optimize=True); print(path, im.size, os.path.getsize(path))


title = Image.new('RGB', (512, 100))
for i, name in enumerate(('hotchix.jpg', 'hotchix2.jpg')): title.paste(Image.open(os.path.join(GAME, 'menu', name)).convert('RGB').crop((0, 0, 256, 100)), (256 * i, 0))
logo = cut(title, 60, 60)
emblem = cut(Image.open(os.path.join(GAME, 'Overlays/Cred.jpg')).convert('RGB').crop((40, 5, 270, 105)), 70, 80)

icon = Image.new('RGB', (128, 128), (255, 255, 255)); icon.paste(stripes(128, 44), (0, 44))
e = scaled(emblem, 116); put(icon, e, 6, 64 - e.height // 2, 0, 2); save(icon, 'icon0.png', (128, 128))

race = Image.open(RACE).convert('RGB')
page = race.resize((900, round(race.height * 900 / race.width)), Image.LANCZOS).crop((60, 8, 900, 508)); foot(page, 176); put(page, scaled(logo, 600), 26, 10, 3, 3)
save(page, 'livearea/contents/bg.png', (840, 500))

page = race.crop((8, 12, race.width, race.height)).resize((960, 544), Image.LANCZOS); foot(page, 200); put(page, scaled(logo, 720), 120, 14, 3, 3)
save(page, 'pic0.png', (960, 544))

gate = Image.new('RGB', (280, 158), (255, 255, 255)); gate.paste(stripes(280, 62), (0, 38))
e = scaled(emblem, 212); put(gate, e, 34, 69 - e.height // 2, 0, 3); save(gate, 'livearea/contents/startup.png', (280, 158))
open(os.path.join(OUT, 'livearea/contents/template.xml'), 'w').write('''<?xml version="1.0" encoding="utf-8"?>
<livearea style="psmobile" format-ver="01.00" content-rev="1">
  <livearea-background>
    <image>bg.png</image>
  </livearea-background>
  <gate>
    <startup-image>startup.png</startup-image>
  </gate>
</livearea>
''')
