# noticefont.py <out.h>: the letters of the port's on-screen messages (src/port/notice.cpp), drawn with the font that comes
# with Pillow (Aileron Regular, public domain, CC0). Two pixels of 4-bit coverage per byte.
import sys
from PIL import Image, ImageDraw, ImageFont
font = ImageFont.load_default(26); H = 34; widths = []; offsets = []; data = bytearray()
for code in range(32, 127):
    w = max(1, round(font.getlength(chr(code)))); im = Image.new('L', (w + (w & 1), H), 0)
    ImageDraw.Draw(im).text((0, 1), chr(code), font=font, fill=255)
    p = [(v + 8) // 17 for v in im.tobytes()]; widths.append(w); offsets.append(len(data))
    data += bytes(p[i] | p[i + 1] << 4 for i in range(0, len(p), 2))
def rows(v, f): return '\n'.join('    ' + ' '.join(f % x + ',' for x in v[i:i + 24]) for i in range(0, len(v), 24))
open(sys.argv[1], 'w').write('''// Made by scripts/noticefont.py from Aileron Regular (CC0).
const int FontHeight = %d;
const unsigned char FontWidths[95] =
{
%s
};
const unsigned short FontOffsets[95] =
{
%s
};
const unsigned char FontPixels[%d] =
{
%s
};
''' % (H, rows(widths, '%d'), rows(offsets, '%d'), len(data), rows(data, '0x%02x')))
print(len(data), 'bytes of pixels')
