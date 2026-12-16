#ifndef LICHESS_DRAW_H
#define LICHESS_DRAW_H
#include <stdint.h>

#define RGB(r, g, b) ((uint32_t)((r) | ((g) << 8) | ((b) << 16) | 0xff000000u))
#define BG RGB(22, 21, 19)
#define PANEL RGB(38, 36, 33)
#define TILE RGB(48, 46, 43)
#define LINE RGB(62, 60, 56)
#define FG RGB(239, 238, 236)
#define MUTED RGB(184, 181, 176)
#define DIM RGB(155, 151, 145)
#define BLUE RGB(111, 178, 240)
#define GREEN RGB(157, 203, 97)
#define ORANGE RGB(255, 165, 83)
#define RED RGB(255, 135, 118)

typedef enum { COORD, SMALL, BODY, ITEM, TITLE, DISPLAY } Font;
typedef enum {
    ONLINE,
    LOCAL,
    SETTINGS,
    HELP,
    EXIT,
    LANGUAGE,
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
    DOCUMENT,
    DETAILS,
    COMPUTER,
    UP_DOWN,
    SHUFFLE,
    REWIND
} Icon;
int draw_init(void);
void present(void);
void shade(int x, int y, int w, int h, uint32_t color, unsigned int alpha);
void knight(int x, int y);
void rect(int x, int y, int w, int h, uint32_t color);
void box(int x, int y, int w, int h, uint32_t color);
void outline(int x, int y, int w, int h, uint32_t color);
void icon(int x, int y, Icon symbol, uint32_t color);
void piece(int x, int y, char kind);
void small_piece(int x, int y, char kind);
void blend(int x, int y, uint32_t color, unsigned int alpha);
int width(Font font, const char *s);
void text(int x, int y, Font font, uint32_t color, const char *s);
void right(int x, int y, Font font, uint32_t color, const char *s);
void center(int x, int y, Font font, uint32_t color, const char *s);
void fit(int x, int y, int max_width, Font font, uint32_t color, const char *s);
void wrap(int x, int y, int max_width, int lines, uint32_t color, const char *s);
#endif
