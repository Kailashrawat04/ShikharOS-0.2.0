"""Optional regeneration only. Build uses the checked-in coverage table."""
from pathlib import Path
import sys
from PIL import ImageFont
font = ImageFont.truetype(sys.argv[1], 16)
with Path("kernel/drivers/glyphs.h").open("w") as out:
    print("/* DejaVu Sans Mono subset. See third_party/FONT-LICENSE. */", file=out)
    print("static const unsigned char glyph[95][20][10] = {",file=out)
    for char in range(32,127):
        mask, (left,top) = font.getmask2(chr(char), mode='L')
        print(" {",file=out)
        for y in range(20):
            vals=[mask.getpixel((x-left,y-top)) if 0<=x-left<mask.size[0] and 0<=y-top<mask.size[1] else 0 for x in range(10)]
            print("  {"+','.join(map(str,vals))+"},",file=out)
        print(" },",file=out)
    print("};",file=out)
