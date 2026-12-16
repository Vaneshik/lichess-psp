#ifndef LICHESS_DRAW_H
#define LICHESS_DRAW_H
#include <stdint.h>

#define RGB(r, g, b) ((uint32_t)((r) | ((g) << 8) | ((b) << 16) | 0xff000000u))
#define BG RGB(15, 23, 35)
#define PANEL RGB(28, 40, 56)
#define TILE RGB(39, 54, 72)
#define LINE RGB(74, 91, 111)
#define FG RGB(250, 252, 255)
#define MUTED RGB(202, 215, 230)
#define DIM RGB(159, 180, 203)
#define BLUE RGB(156, 212, 255)
#define GREEN RGB(174, 223, 133)
#define GOLD RGB(255, 215, 147)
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
void wallpaper(void);
void shade(int x, int y, int w, int h, uint32_t color, unsigned int alpha);
void category(int x, int y, int index, int size, int opacity);
void menu_icon(int x, int y, Icon symbol, int size, int opacity);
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
