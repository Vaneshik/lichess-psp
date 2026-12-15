#ifndef LICHESS_DRAW_H
#define LICHESS_DRAW_H
#include <stdint.h>

#define RGB(r, g, b) ((uint32_t)((r) | ((g) << 8) | ((b) << 16) | 0xff000000u))
#define BG RGB(14, 27, 41)
#define FG RGB(250, 249, 235)
#define MUTED RGB(167, 188, 198)
#define MINT RGB(135, 231, 195)
#define GOLD RGB(255, 207, 123)
#define RED RGB(255, 146, 136)
#define PANEL RGB(26, 45, 59)
#define LINE RGB(46, 68, 80)

typedef enum { SMALL, BODY, ITEM, TITLE, DISPLAY } Font;
typedef enum {
    ONLINE,
    LOCAL,
    SETTINGS,
    HELP,
    EXIT,
    PLUS,
    GAMES,
    CROSS,
    CIRCLE,
    SQUARE,
    TRIANGLE,
    ARROWS,
    NEXT,
    CLOCK,
    PLAY,
    DRAW,
    FLAG,
    WIFI,
    BACK,
    TICK
} Icon;
int draw_init(void);
void present(void);
void background(void);
void rect(int x, int y, int w, int h, uint32_t color);
void box(int x, int y, int w, int h, uint32_t color);
void outline(int x, int y, int w, int h, uint32_t color);
void icon(int x, int y, Icon symbol, uint32_t color);
void piece(int x, int y, char kind);
int width(Font font, const char *s);
void text(int x, int y, Font font, uint32_t color, const char *s);
void right(int x, int y, Font font, uint32_t color, const char *s);
void fit(int x, int y, int max_width, Font font, uint32_t color, const char *s);
void wrap(int x, int y, int max_width, int lines, uint32_t color, const char *s);
#endif
