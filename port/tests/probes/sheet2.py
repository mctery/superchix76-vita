import sys
from PIL import Image
fs = sys.argv[2:]; w, h = 480, 288; n = 4; m = Image.new('RGB', (w * n, h * ((len(fs) + n - 1) // n)))
for i, f in enumerate(fs): m.paste(Image.open(f).convert('RGB').resize((w, h)), (w * (i % n), h * (i // n)))
m.save(sys.argv[1], quality=85)
