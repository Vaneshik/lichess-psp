"""Rebuild the embedded Inter bitmap strikes from Inter[opsz,wght].ttf (freetype-py)."""
from pathlib import Path
import struct
import sys
import freetype

# Size, weight and baseline from the top of each text line. Order matches draw.h.
STRIKES = ((10, 650, 10), (12, 550, 12), (14, 620, 14), (19, 700, 19), (27, 740, 27))


def bake(path):
    face = freetype.Face(path)
    offsets = []
    data = bytearray()
    for size, weight, baseline in STRIKES:
        face.set_var_design_coords((14, weight))
        face.set_pixel_sizes(0, size)
        for code in range(32, 127):
            face.load_char(chr(code), freetype.FT_LOAD_RENDER | freetype.FT_LOAD_TARGET_LIGHT)
            glyph = face.glyph
            pixels = glyph.bitmap
            offsets.append(len(data))
            data.extend(struct.pack("<BbbBB", round(glyph.advance.x / 64), glyph.bitmap_left,
                                    baseline - glyph.bitmap_top, pixels.width, pixels.rows))
            data.extend(pixels.buffer)
    header = b"".join(struct.pack("<I", len(offsets) * 4 + offset) for offset in offsets)
    return header + data


if __name__ == "__main__":
    target = Path(__file__).resolve().parents[1] / "assets" / "inter.bin"
    target.write_bytes(bake(sys.argv[1]))
