# sheet.py <out.png> <image>...: the pictures side by side (2 or 3 per row) with their names, for a quick look.
import os, sys
from PIL import Image, ImageDraw
out, files = sys.argv[1], sys.argv[2:]
pics = [Image.open(f).convert('RGB') for f in files]
cols = 1 if len(pics) == 1 else 2 if len(pics) < 5 else 3
w = 1800 // cols
pics = [p.resize((w, round(p.height * w / p.width)), Image.LANCZOS) for p in pics]
h = max(p.height for p in pics) + 18
sheet = Image.new('RGB', (w * cols, h * ((len(pics) + cols - 1) // cols)), (40, 40, 40))
d = ImageDraw.Draw(sheet)
for i, (p, f) in enumerate(zip(pics, files)):
    x, y = i % cols * w, i // cols * h
    sheet.paste(p, (x, y + 18)); d.text((x + 4, y + 3), os.path.basename(f), fill=(255, 255, 0))
sheet.save(out)
