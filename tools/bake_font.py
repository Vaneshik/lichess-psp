"""Build the embedded Roboto bitmap strikes from Roboto[wdth,wght].ttf (freetype-py)."""
from pathlib import Path
import struct
import sys
import freetype

# Size, weight and baseline from the top of each text line. Order matches draw.h.
STRIKES = ((9, 720, 9), (11, 500, 11), (13, 420, 13), (15, 520, 15),
           (20, 480, 20), (27, 440, 27))
CHARS = (''.join(map(chr, range(32, 127))) +
         ''.join(map(chr, range(0x410, 0x450))) + 'Ёё•…–½×')


def bake(path):
    face = freetype.Face(path)
    offsets = []
    data = bytearray()
    for size, weight, baseline in STRIKES:
        face.set_var_design_coords((weight, 100))
        face.set_pixel_sizes(0, size)
        for char in CHARS:
            if not face.get_char_index(ord(char)):
                raise ValueError(f"Missing glyph for {char}")
            face.load_char(char, freetype.FT_LOAD_RENDER | freetype.FT_LOAD_TARGET_LIGHT)
            glyph = face.glyph
            pixels = glyph.bitmap
            offsets.append(len(data))
            data.extend(struct.pack("<BbbBB", round(glyph.advance.x / 64), glyph.bitmap_left,
                                    baseline - glyph.bitmap_top, pixels.width, pixels.rows))
            data.extend(pixels.buffer)
    header = b"".join(struct.pack("<I", len(offsets) * 4 + offset) for offset in offsets)
    return header + data


if __name__ == "__main__":
    target = Path(__file__).resolve().parents[1] / "assets" / "roboto.bin"
    target.write_bytes(bake(sys.argv[1]))
