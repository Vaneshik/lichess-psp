    .section .rodata
    .balign 4
    .global font_data
font_data:
    .incbin "assets/inter.bin"

    .macro image name
    .balign 4
    .global \name\()_png, \name\()_end
\name\()_png:
    .incbin "assets/\name\().png"
\name\()_end:
    .endm
    image cover
    image pieces
    image icons
