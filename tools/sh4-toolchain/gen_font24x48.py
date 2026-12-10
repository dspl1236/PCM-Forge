"""gen_font24x48.py OUT.h [SIZE]: 24x48 1bpp ASCII 32..126 from consolab.ttf (Consolas Bold), for the big
state word and the big headline. Row words: bit 23 = leftmost pixel. Also writes OUT.png (a preview sheet)."""
import sys
from PIL import Image, ImageDraw, ImageFont

out = sys.argv[1]
size = int(sys.argv[2]) if len(sys.argv) > 2 else 42
W, H = 24, 48
font = ImageFont.truetype(r"C:\Windows\Fonts\consolab.ttf", size)
asc, desc = font.getmetrics()
top = (H - (asc + desc)) // 2
adv = font.getlength("M")
x0 = int(round((W - adv) / 2.0))
sheet = Image.new("L", (W * 16 + 2, H * 6 + 2), 0)
rows_all = []
for code in range(32, 127):
    im = Image.new("L", (W, H), 0)
    ImageDraw.Draw(im).text((x0, top), chr(code), fill=255, font=font)
    bw = im.point(lambda v: 255 if v >= 120 else 0)
    px = bw.load()
    rows = []
    for y in range(H):
        v = 0
        for x in range(W):
            if px[x, y]:
                v |= 0x800000 >> x
        rows.append(v)
    rows_all.append(rows)
    i = code - 32
    sheet.paste(bw, (1 + (i % 16) * W, 1 + (i // 16) * H))
with open(out, "w", encoding="ascii", newline="\n") as f:
    f.write("/* 24x48 1bpp ASCII 32..126 from consolab.ttf size %d (advance %.2f px, ascent %d, descent %d).\n"
            "   Row words: bit 23 = leftmost pixel. Made by gen_font24x48.py. */\n" % (size, adv, asc, desc))
    f.write("#define FONT24_W 24\n#define FONT24_H 48\n")
    f.write("static const unsigned FONT24X48[95][48] = {\n")
    for i, rows in enumerate(rows_all):
        ch = chr(32 + i)
        f.write("  {" + ",".join("0x%06x" % v for v in rows) + "}, /* %s */\n" % ("backslash" if ch == "\\" else ch))
    f.write("};\n")
sheet.save(out.rsplit(".", 1)[0] + ".png")
print("size", size, "advance %.2f" % adv, "asc", asc, "desc", desc, "top", top, "x0", x0)
