"""gen_font12x24.py OUT.h [SIZE]: 12x24 1bpp ASCII 32..126 from consola.ttf, the same way font8x16.h was
made (8x16 from size 14). Row words: bit 15 = leftmost pixel. Also writes OUT.png (a preview sheet)."""
import sys
from PIL import Image, ImageDraw, ImageFont

out = sys.argv[1]
size = int(sys.argv[2]) if len(sys.argv) > 2 else 21
W, H = 12, 24
font = ImageFont.truetype(r"C:\Windows\Fonts\consola.ttf", size)
asc, desc = font.getmetrics()
top = (H - (asc + desc)) // 2
adv = font.getlength("M")
x0 = int(round((W - adv) / 2.0))
rows_all = []
sheet = Image.new("L", (W * 16 + 2, H * 6 + 2), 0)
for code in range(32, 127):
    im = Image.new("L", (W, H), 0)
    ImageDraw.Draw(im).text((x0, top), chr(code), fill=255, font=font)
    bw = im.point(lambda v: 255 if v >= 112 else 0)
    px = bw.load()
    rows = []
    for y in range(H):
        v = 0
        for x in range(W):
            if px[x, y]:
                v |= 0x8000 >> x
        rows.append(v)
    rows_all.append(rows)
    i = code - 32
    sheet.paste(bw, (1 + (i % 16) * W, 1 + (i // 16) * H))
with open(out, "w", encoding="ascii", newline="\n") as f:
    f.write("/* 12x24 1bpp ASCII 32..126 from consola.ttf size %d (advance %.2f px, ascent %d, descent %d).\n"
            "   Row words: bit 15 = leftmost pixel. Made by gen_font12x24.py. */\n" % (size, adv, asc, desc))
    f.write("#define FONT12_W 12\n#define FONT12_H 24\n")
    f.write("static const unsigned short FONT12X24[95][24] = {\n")
    for i, rows in enumerate(rows_all):
        ch = chr(32 + i)
        f.write("  {" + ",".join("0x%04x" % v for v in rows) + "}, /* %s */\n" % ("backslash" if ch == "\\" else ch))
    f.write("};\n")
sheet.resize((sheet.width * 3, sheet.height * 3), Image.NEAREST).save(out.rsplit(".", 1)[0] + ".png")
print("size", size, "advance %.2f" % adv, "asc", asc, "desc", desc, "top", top, "x0", x0)
