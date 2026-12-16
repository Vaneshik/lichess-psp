    .section .rodata
    .balign 4
    .global font_data
font_data:
    .incbin "assets/roboto.bin"

    .macro image name
    .balign 4
    .global \name\()_png, \name\()_end
\name\()_png:
    .incbin "assets/\name\().png"
\name\()_end:
    .endm
    image knight
    image cover
    image categories
    image pieces
    image icons
