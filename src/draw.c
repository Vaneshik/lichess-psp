#include "draw.h"
#include <ctype.h>
#include <png.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <string.h>

/* Blend in cached RAM and copy once to the idle display buffer. */
static uint32_t canvas[512 * 272] __attribute__((aligned(64)));
static uint32_t cover[480 * 272], pieces[168 * 56], icons[320 * 16];
extern const unsigned char cover_png[], cover_end[], pieces_png[], pieces_end[], icons_png[],
    icons_end[];
extern const uint32_t font_data[];

static int decode(const unsigned char *start, const unsigned char *end, uint32_t *pixels,
                  unsigned int w, unsigned int h) {
    png_image image = {0};
    image.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_memory(&image, start, (uintptr_t)end - (uintptr_t)start))
        return 0;
    image.format = PNG_FORMAT_RGBA;
    int ok = image.width == w && image.height == h &&
             png_image_finish_read(&image, NULL, pixels, 0, NULL);
    png_image_free(&image);
    return ok;
}
int draw_init(void) {
    pspDebugScreenInit();
    return decode(cover_png, cover_end, cover, 480, 272) &&
           decode(pieces_png, pieces_end, pieces, 168, 56) &&
           decode(icons_png, icons_end, icons, 320, 16);
}
void present(void) {
    static int frame = 1;
    void *buffer = (void *)(0x44000000u + (unsigned int)frame * sizeof(canvas));
    memcpy(buffer, canvas, sizeof(canvas));
    __asm__ volatile("sync" ::: "memory");
    sceDisplaySetFrameBuf(buffer, 512, PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
    frame ^= 1;
}
void background(void) {
    for (int row = 0; row < 272; ++row)
        memcpy(canvas + row * 512, cover + row * 480, 480 * sizeof(uint32_t));
}
void rect(int x, int y, int w, int h, uint32_t color) {
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    if (x + w > 480)
        w = 480 - x;
    if (y + h > 272)
        h = 272 - y;
    for (int row = y; row < y + h; ++row)
        for (int col = x; col < x + w; ++col)
            canvas[row * 512 + col] = color;
}
void box(int x, int y, int w, int h, uint32_t color) {
    rect(x + 3, y, w - 6, h, color);
    rect(x + 1, y + 1, w - 2, h - 2, color);
    rect(x, y + 3, w, h - 6, color);
}
void outline(int x, int y, int w, int h, uint32_t color) {
    rect(x, y, w, 2, color);
    rect(x, y + h - 2, w, 2, color);
    rect(x, y, 2, h, color);
    rect(x + w - 2, y, 2, h, color);
}
static void blend(int x, int y, uint32_t color, unsigned int alpha) {
    if (!alpha || (unsigned)x >= 480 || (unsigned)y >= 272)
        return;
    uint32_t *dest = &canvas[y * 512 + x];
    if (alpha >= 255) {
        *dest = color | 0xff000000;
        return;
    }
    /* Red and blue can be blended in parallel with a spare byte between them. */
    unsigned int rb = (color & 0xff00ff) * alpha + (*dest & 0xff00ff) * (256 - alpha);
    unsigned int g = (color & 0xff00) * alpha + (*dest & 0xff00) * (256 - alpha);
    *dest = 0xff000000 | ((rb >> 8) & 0xff00ff) | ((g >> 8) & 0xff00);
}
void icon(int x, int y, Icon symbol, uint32_t color) {
    for (int row = 0; row < 16; ++row)
        for (int col = 0; col < 16; ++col)
            blend(x + col, y + row, color, icons[row * 320 + symbol * 16 + col] >> 24);
}
void piece(int x, int y, char kind) {
    const char *kinds = "pnbrqk";
    const char *index = strchr(kinds, tolower((unsigned char)kind));
    if (!index || !kind)
        return;
    int offset = (int)(index - kinds) * 28 + (islower((unsigned char)kind) ? 28 * 168 : 0);
    for (int row = 0; row < 28; ++row)
        for (int col = 0; col < 28; ++col) {
            uint32_t pixel = pieces[offset + row * 168 + col];
            blend(x + col, y + row, pixel, pixel >> 24);
        }
}

/* tools/bake_font.py stores a little-endian offset per printable ASCII glyph,
 * then advance, signed x/y bearing, width, height and the coverage bitmap. */
static const unsigned char *glyph(Font font, unsigned char c) {
    if (c < 32 || c > 126)
        c = '?';
    return (const unsigned char *)font_data + font_data[font * 95 + c - 32];
}
int width(Font font, const char *s) {
    int w = 0;
    while (*s)
        w += glyph(font, *s++)[0] + (font == SMALL);
    return w;
}
void text(int x, int y, Font font, uint32_t color, const char *s) {
    while (*s && x < 480) {
        const unsigned char *g = glyph(font, *s++);
        int left = x + (int8_t)g[1], top = y + (int8_t)g[2];
        for (int row = 0; row < g[4]; ++row)
            for (int col = 0; col < g[3]; ++col)
                blend(left + col, top + row, color, g[5 + row * g[3] + col]);
        x += g[0] + (font == SMALL);
    }
}
void right(int x, int y, Font font, uint32_t color, const char *s) {
    text(x - width(font, s), y, font, color, s);
}
void fit(int x, int y, int max_width, Font font, uint32_t color, const char *s) {
    if (width(font, s) <= max_width) {
        text(x, y, font, color, s);
        return;
    }
    char buf[64];
    int n = 0, w = width(font, "...");
    while (s[n] && n < 60 && (w += glyph(font, s[n])[0] + (font == SMALL)) <= max_width)
        ++n;
    memcpy(buf, s, n);
    strcpy(buf + n, "...");
    text(x, y, font, color, buf);
}
void wrap(int x, int y, int max_width, int lines, uint32_t color, const char *s) {
    for (int line = 0; line < lines && *s; ++line) {
        char buf[96];
        int n = 0, space = 0, w = 0;
        while (s[n] && s[n] != '\n' && n < 95 && (w += glyph(BODY, s[n])[0]) <= max_width) {
            if (s[n] == ' ')
                space = n;
            ++n;
        }
        if (space && s[n] && s[n] != ' ' && s[n] != '\n')
            n = space;
        memcpy(buf, s, n);
        buf[n] = 0;
        text(x, y + 17 * line, BODY, color, buf);
        s += n;
        while (*s == ' ' || *s == '\n')
            ++s;
    }
}
