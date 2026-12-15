# Embedded artwork

The normal build uses the checked-in PNGs and bitmap font. To regenerate the
PNGs after editing the original SVGs, run these commands from the project root
with `rsvg-convert` (librsvg 2.63.4).

```sh
rsvg-convert assets/cover.svg -o assets/cover.png
rsvg-convert assets/cover.svg --width=216 --height=122.4 --page-width=144 --page-height=80 --left=-72 --top=-18 -o assets/icon.png
rsvg-convert assets/pieces.svg -o assets/pieces.png
rsvg-convert assets/icons.svg -o assets/icons.png
```

The two piece rows are White and Black, in pawn, knight, bishop, rook, queen,
king order. Each square is 28×28. The 16×16 icons follow `Icon` in
`src/draw.h`.

To rebuild `assets/inter.bin`, install `freetype-py` 2.5.1 and download the
[Inter variable font](https://github.com/google/fonts/blob/e1d6480102fed30739fead0faee463101f892c8f/ofl/inter/Inter%5Bopsz%2Cwght%5D.ttf)
as `Inter.ttf` outside the repository. Run
`python3 tools/bake_font.py /path/to/Inter.ttf`. The output contains five sizes
of printable ASCII glyphs. See [the font license](../third-party-licenses/inter/OFL.txt).
