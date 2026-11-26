import sys, glob, os
from PIL import Image, ImageDraw
names = sys.argv[2:]
ims = [(n, Image.open(f"out/{n}.png").convert("RGB")) for n in names]
cols = min(4, len(ims)); rows = (len(ims) + cols - 1) // cols
w, h = ims[0][1].size
sheet = Image.new("RGB", (cols * (w + 4), rows * (h + 14)), (40, 40, 40))
d = ImageDraw.Draw(sheet)
for i, (n, im) in enumerate(ims):
    x = (i % cols) * (w + 4); y = (i // cols) * (h + 14)
    sheet.paste(im, (x, y + 12)); d.text((x + 2, y), n, fill=(255, 255, 0))
sheet.save(sys.argv[1])
