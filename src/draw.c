#include "draw.h"
#include <ctype.h>
#include <png.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <string.h>

/* Blend in cached RAM and copy once to the idle display buffer. */
static uint32_t canvas[512 * 272] __attribute__((aligned(64)));
static uint32_t mark[36 * 36], pieces[204 * 100], icons[768 * 32];
static uint32_t backdrop[480 * 272], tabs[192 * 48];
extern const unsigned char cover_png[], cover_end[], categories_png[], categories_end[];
extern const unsigned char knight_png[], knight_end[], pieces_png[], pieces_end[], icons_png[],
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
    return decode(cover_png, cover_end, backdrop, 480, 272) &&
           decode(categories_png, categories_end, tabs, 192, 48) &&
           decode(knight_png, knight_end, mark, 36, 36) &&
           decode(pieces_png, pieces_end, pieces, 204, 100) &&
           decode(icons_png, icons_end, icons, 768, 32);
}
void wallpaper(void) {
    for (int y = 0; y < 272; ++y)
        memcpy(canvas + y * 512, backdrop + y * 480, 480 * sizeof(*canvas));
}
void present(void) {
    static int frame = 1;
    void *buffer = (void *)(0x44000000u + (unsigned int)frame * sizeof(canvas));
    memcpy(buffer, canvas, sizeof(canvas));
    __asm__ volatile("sync" ::: "memory");
    sceDisplaySetFrameBuf(buffer, 512, PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
    frame ^= 1;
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
void blend(int x, int y, uint32_t color, unsigned int alpha) {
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
void shade(int x, int y, int w, int h, uint32_t color, unsigned int alpha) {
    for (int row = y; row < y + h; ++row)
        for (int col = x; col < x + w; ++col)
            blend(col, row, color, alpha);
}
void icon(int x, int y, Icon symbol, uint32_t color) {
    for (int row = 0; row < 16; ++row)
        for (int col = 0; col < 16; ++col) {
            const uint32_t *p = icons + row * 2 * 768 + symbol * 32 + col * 2;
            unsigned a = (p[0] >> 24) + (p[1] >> 24) + (p[768] >> 24) + (p[769] >> 24);
            blend(x + col, y + row, color, (a + 2) / 4);
        }
}
/* Scale a menu glyph about its centre as focus moves across the icon strip. */
static void menu_glyph(int x, int y, const uint32_t *mask, int stride, int source, int size,
                       int opacity) {
    int scale = source * 256 / size;
    for (int j = 0; j < size; ++j) {
        int sy = (j * scale + scale / 2) - 128;
        int dy = sy & 255;
        const uint32_t *top = mask + (sy >> 8) * stride;
        const uint32_t *bottom = (sy >> 8) + 1 < source ? top + stride : top;
        for (int i = 0; i < size; ++i) {
            int sx = (i * scale + scale / 2) - 128;
            int dx = sx & 255;
            int a = sx >> 8, b = a + 1 < source ? a + 1 : a;
            int upper = (top[a] >> 24) * (256 - dx) + (top[b] >> 24) * dx;
            int lower = (bottom[a] >> 24) * (256 - dx) + (bottom[b] >> 24) * dx;
            int coverage = ((upper * (256 - dy) + lower * dy) >> 16) * opacity / 255;
            int px = x + i - size / 2, py = y + j - size / 2;
            blend(px + 1, py + 2, RGB(0, 10, 29), coverage / 2);
            blend(px, py, FG, coverage);
        }
    }
}
void category(int x, int y, int index, int size, int opacity) {
    menu_glyph(x, y, tabs + 48 * index, 192, 48, size, opacity);
}
void menu_icon(int x, int y, Icon symbol, int size, int opacity) {
    menu_glyph(x, y, icons + 32 * symbol, 768, 32, size, opacity);
}
void knight(int x, int y) {
    for (int row = 0; row < 36; ++row)
        for (int col = 0; col < 36; ++col)
            blend(x + col, y + row, FG, mark[row * 36 + col] >> 24);
}
static void draw_piece(int x, int y, char kind, int size, int top) {
    const char *kinds = "pnbrqk";
    const char *index = strchr(kinds, tolower((unsigned char)kind));
    if (!index || !kind)
        return;
    int offset =
        (int)(index - kinds) * size + (top + (islower((unsigned char)kind) ? size : 0)) * 204;
    for (int row = 0; row < size; ++row)
        for (int col = 0; col < size; ++col) {
            uint32_t pixel = pieces[offset + row * 204 + col];
            blend(x + col, y + row, pixel, pixel >> 24);
        }
}
void piece(int x, int y, char kind) {
    draw_piece(x, y, kind, 34, 0);
}
void small_piece(int x, int y, char kind) {
    draw_piece(x, y, kind, 16, 68);
}

/* Each strike uses the character order in tools/bake_font.py. Advance on
 * whole UTF-8 characters, including when fitting a line to the screen. */
static const unsigned char *glyph(Font font, const char **text) {
    const unsigned char *s = (const unsigned char *)*text;
    unsigned int cp = *s++;
    if (cp >= 128) {
        int n = cp >= 240 ? 3 : cp >= 224 ? 2 : 1;
        cp &= 0x7f >> (n + 1);
        while (n-- && (*s & 0xc0) == 0x80)
            cp = (cp << 6) | (*s++ & 63);
    }
    *text = (const char *)s;
    int i = '?' - 32;
    if (cp >= 32 && cp <= 126)
        i = cp - 32;
    else if (cp >= 0x410 && cp < 0x450)
        i = 95 + cp - 0x410;
    else {
        static const unsigned short extra[] = {0x401, 0x451, 0x2022, 0x2026, 0x2013, 0xbd, 0xd7};
        for (int k = 0; k < 7; ++k)
            if (extra[k] == cp)
                i = 159 + k;
    }
    return (const unsigned char *)font_data + font_data[font * 166 + i];
}
int width(Font font, const char *s) {
    int w = 0;
    while (*s)
        w += glyph(font, &s)[0];
    return w;
}
void text(int x, int y, Font font, uint32_t color, const char *s) {
    while (*s && x < 480) {
        const unsigned char *g = glyph(font, &s);
        int left = x + (int8_t)g[1], top = y + (int8_t)g[2];
        for (int row = 0; row < g[4]; ++row)
            for (int col = 0; col < g[3]; ++col)
                blend(left + col, top + row, color, g[5 + row * g[3] + col]);
        x += g[0];
    }
}
void right(int x, int y, Font font, uint32_t color, const char *s) {
    text(x - width(font, s), y, font, color, s);
}
void center(int x, int y, Font font, uint32_t color, const char *s) {
    text(x - width(font, s) / 2, y, font, color, s);
}
static const char *line_end(const char *s, Font font, int available, int wrap_words) {
    const char *space = NULL;
    while (*s && *s != '\n') {
        const char *start = s;
        if (*s == ' ')
            space = s;
        available -= glyph(font, &s)[0];
        if (available < 0)
            return wrap_words && space ? space : start;
    }
    return s;
}
void fit(int x, int y, int max_width, Font font, uint32_t color, const char *s) {
    if (width(font, s) <= max_width) {
        text(x, y, font, color, s);
        return;
    }
    const char *end = line_end(s, font, max_width - width(font, "…"), 0);
    char buf[256];
    if (end - s + 4 > (int)sizeof(buf))
        return;
    memcpy(buf, s, end - s);
    strcpy(buf + (end - s), "…");
    text(x, y, font, color, buf);
}
void wrap(int x, int y, int max_width, int lines, uint32_t color, const char *s) {
    for (int line = 0; line < lines && *s; ++line) {
        const char *end = line_end(s, BODY, max_width, 1);
        char buf[256];
        if (end - s >= (int)sizeof(buf))
            return;
        memcpy(buf, s, end - s);
        buf[end - s] = 0;
        text(x, y + 17 * line, BODY, color, buf);
        s = end;
        while (*s == ' ' || *s == '\n')
            ++s;
    }
}
