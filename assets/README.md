# Embedded artwork

The normal build uses the checked-in PNGs and bitmap font. To regenerate the
PNGs after editing the original SVGs, run these commands from the project root
with `rsvg-convert` (librsvg 2.63.4).

```sh
rsvg-convert assets/knight.svg -o assets/knight.png
rsvg-convert assets/cover.svg -o assets/cover.png
rsvg-convert assets/cover.svg --width=192 --height=108.8 --page-width=144 --page-height=80 --left=-66 --top=-14 --background-color='#161513' -o assets/icon.png
rsvg-convert assets/pieces.svg -o assets/pieces.png
rsvg-convert assets/icons.svg -o assets/icons.png
```

The sheet pairs White and Black rows at 34×34 for the board and 16×16 for
player names, material and color selection. Each row is in pawn, knight,
bishop, rook, queen, king order. The 16×16 icons follow `Icon` in `src/draw.h`.

To rebuild `assets/roboto.bin`, install `freetype-py` 2.5.1 and download the
[Roboto variable font](https://github.com/google/fonts/blob/6183fc0d26361f6ddfd6f6b7a736e1467c6d8a43/ofl/roboto/Roboto%5Bwdth%2Cwght%5D.ttf)
as `Roboto.ttf` outside the repository. Run
`python3 tools/bake_font.py /path/to/Roboto.ttf`. The output contains six sizes
of Latin, Cyrillic and punctuation glyphs. See [the font license](../third-party-licenses/roboto/OFL.txt).
