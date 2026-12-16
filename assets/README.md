# Embedded artwork

The normal build uses the checked-in PNGs and bitmap font. To regenerate the
PNGs after editing the original SVGs, run these commands from the project root
with `rsvg-convert` (librsvg 2.63.4).

```sh
rsvg-convert assets/knight.svg -o assets/knight.png
rsvg-convert assets/cover.svg -o assets/cover.png
rsvg-convert assets/icon.svg -o assets/icon.png
rsvg-convert assets/categories.svg -o assets/categories.png
rsvg-convert assets/pieces.svg -o assets/pieces.png
rsvg-convert -z 2 assets/icons.svg -o assets/icons.png
```

The sheet pairs White and Black rows at 34×34 for the board and 16×16 for
player names, material and color selection. Each row is in pawn, knight,
bishop, rook, queen, king order. The 32×32 action icons follow `Icon` in
`src/draw.h` and also render at 16×16 in button hints. The 48×48 categories
follow the tab order in `src/ui.h`. The app and its XMB background use the
same wave artwork.

To rebuild `assets/roboto.bin`, install `freetype-py` 2.5.1 and download the
[Roboto variable font](https://github.com/google/fonts/blob/6183fc0d26361f6ddfd6f6b7a736e1467c6d8a43/ofl/roboto/Roboto%5Bwdth%2Cwght%5D.ttf)
as `Roboto.ttf` outside the repository. Run
`python3 tools/bake_font.py /path/to/Roboto.ttf`. The output contains six sizes
of Latin, Cyrillic and punctuation glyphs. See [the font license](../third-party-licenses/roboto/OFL.txt).
