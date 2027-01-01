"""Puts PPM previews side by side in one PNG. Needs Pillow: sheet.py OUT.png IN.ppm..."""
import sys
from PIL import Image
ims = [Image.open(p) for p in sys.argv[2:]]
w, h, g = *ims[0].size, 10
out = Image.new("RGB", (g + len(ims) * (w + g), h + 2 * g), (90, 90, 90))
for i, im in enumerate(ims):
    out.paste(im, (g + i * (w + g), g))
out.save(sys.argv[1])
