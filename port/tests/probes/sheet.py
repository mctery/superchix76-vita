# sheet.py <out.jpg> <columns> <pictures...>: a contact sheet
import sys
from PIL import Image, ImageDraw
fs = sys.argv[3:]; n = int(sys.argv[2]); w, h = 480, 290
s = Image.new('RGB', (w * n, h * ((len(fs) + n - 1) // n)))
for i, f in enumerate(fs):
    im = Image.open(f).convert('RGB'); im.thumbnail((w, h)); s.paste(im, (i % n * w, i // n * h))
    ImageDraw.Draw(s).text((i % n * w + 5, i // n * h + 5), f.split('/')[-1][:-4], fill=(255, 255, 0))
s.save(sys.argv[1])
