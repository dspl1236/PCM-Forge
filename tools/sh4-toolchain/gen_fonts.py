"""gen_fonts.py REGULAR.ttf BOLD.ttf [OUTDIR]: the three 1bpp bitmap fonts of the status screens
(font8x16.h, font12x24.h and their bold forms font8x16b.h, font12x24b.h, and font24x48.h (bold),
ASCII 32..126), each with a preview sheet (.png).

Made from Cascadia Mono, the static Regular and Bold of Microsoft's release v2407.24
(https://github.com/microsoft/cascadia-code/releases, CascadiaCode-2407.24.zip:
ttf/static/CascadiaMono-Regular.ttf, ttf/static/CascadiaMono-Bold.ttf), which is licensed under
the SIL Open Font License 1.1: see FONTS-OFL.txt next to this script. The headers are derived
from that font and carry the same licence. Do not make them from the copy of Cascadia Mono that
comes with Windows: that copy is under the Windows licence.

Each glyph is drawn into its fixed cell (the largest size whose advance fits the cell width,
centred), then cut to black and white. Formats (as the programs read them):
  font8x16.h   FONT8X16[95][16]   unsigned char,  bit 7  = leftmost pixel   (regular)
  font12x24.h  FONT12X24[95][24]  unsigned short, bit 15 = leftmost pixel   (regular)
  font8x16b.h  FONT8X16B[95][16]  as font8x16.h                             (bold)
  font12x24b.h FONT12X24B[95][24] as font12x24.h                            (bold)
  font24x48.h  FONT24X48[95][48]  unsigned,       bit 23 = leftmost pixel   (bold)
"""
import os
import sys
from PIL import Image, ImageDraw, ImageFont

LICENCE = ("Derived from Cascadia Mono v2407.24, Copyright (c) 2019 - Present, Microsoft Corporation,\n"
           "   with Reserved Font Name Cascadia Code. Licensed under the SIL Open Font License 1.1:\n"
           "   see FONTS-OFL.txt. Made by gen_fonts.py.")


def fit(path, W):
    size = 4
    while ImageFont.truetype(path, size + 1).getlength("M") <= W:
        size += 1
    return size, ImageFont.truetype(path, size)


def glyphs(path, W, H, threshold, top_bit):
    size, font = fit(path, W)
    asc, desc = font.getmetrics()
    top = (H - (asc + desc)) // 2
    adv = font.getlength("M")
    x0 = int(round((W - adv) / 2.0))
    sheet = Image.new("L", (W * 16 + 2, H * 6 + 2), 0)
    rows_all = []
    for code in range(32, 127):
        im = Image.new("L", (W, H), 0)
        ImageDraw.Draw(im).text((x0, top), chr(code), fill=255, font=font)
        bw = im.point(lambda v: 255 if v >= threshold else 0)
        px = bw.load()
        rows = []
        for y in range(H):
            v = 0
            for x in range(W):
                if px[x, y]:
                    v |= top_bit >> x
            rows.append(v)
        rows_all.append(rows)
        i = code - 32
        sheet.paste(bw, (1 + (i % 16) * W, 1 + (i // 16) * H))
    return rows_all, sheet, "size %d, advance %.2f px, ascent %d, descent %d" % (size, adv, asc, desc)


def write(out, head, defines, decl, fmt, rows_all, sheet):
    with open(out, "w", encoding="ascii", newline="\n") as f:
        f.write("/* %s\n   %s */\n" % (head, LICENCE))
        f.write(defines)
        f.write(decl + " = {\n")
        for i, rows in enumerate(rows_all):
            ch = chr(32 + i)
            f.write("  {" + ",".join(fmt % v for v in rows) + "}, /* %s */\n" % ("backslash" if ch == "\\" else ch))
        f.write("};\n")
    sheet.resize((sheet.width * 3, sheet.height * 3), Image.NEAREST).save(out.rsplit(".", 1)[0] + ".png")


def main():
    regular, bold = sys.argv[1], sys.argv[2]
    outdir = sys.argv[3] if len(sys.argv) > 3 else os.path.dirname(os.path.abspath(__file__))
    r, s, m = glyphs(regular, 8, 16, 112, 0x80)
    write(os.path.join(outdir, "font8x16.h"), "8x16 1bpp ASCII 32..126, Cascadia Mono Regular (%s). Row bytes MSB=leftmost pixel." % m,
          "#define FONT_FIRST 32\n#define FONT_LAST 126\n#define FONT_W 8\n#define FONT_H 16\n",
          "static const unsigned char FONT8X16[95][16]", "0x%02x", r, s)
    print("font8x16 ", m)
    r, s, m = glyphs(regular, 12, 24, 112, 0x8000)
    write(os.path.join(outdir, "font12x24.h"), "12x24 1bpp ASCII 32..126, Cascadia Mono Regular (%s).\n   Row words: bit 15 = leftmost pixel." % m,
          "#define FONT12_W 12\n#define FONT12_H 24\n",
          "static const unsigned short FONT12X24[95][24]", "0x%04x", r, s)
    print("font12x24", m)
    r, s, m = glyphs(bold, 8, 16, 112, 0x80)
    write(os.path.join(outdir, "font8x16b.h"), "8x16 1bpp ASCII 32..126, Cascadia Mono Bold (%s). Row bytes MSB=leftmost pixel.\n"
          "   Same cell and macros as font8x16.h (include that first)." % m, "",
          "static const unsigned char FONT8X16B[95][16]", "0x%02x", r, s)
    print("font8x16b", m)
    r, s, m = glyphs(bold, 12, 24, 112, 0x8000)
    write(os.path.join(outdir, "font12x24b.h"), "12x24 1bpp ASCII 32..126, Cascadia Mono Bold (%s).\n"
          "   Row words: bit 15 = leftmost pixel. Same cell and macros as font12x24.h (include that first)." % m, "",
          "static const unsigned short FONT12X24B[95][24]", "0x%04x", r, s)
    print("font12x24b", m)
    r, s, m = glyphs(bold, 24, 48, 120, 0x800000)
    write(os.path.join(outdir, "font24x48.h"), "24x48 1bpp ASCII 32..126, Cascadia Mono Bold (%s).\n   Row words: bit 23 = leftmost pixel." % m,
          "#define FONT24_W 24\n#define FONT24_H 48\n",
          "static const unsigned FONT24X48[95][48]", "0x%06x", r, s)
    print("font24x48", m)


if __name__ == "__main__":
    main()
