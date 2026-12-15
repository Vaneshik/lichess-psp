#ifndef LICHESS_UI_H
#define LICHESS_UI_H
#include "app.h"
#include "draw.h"

typedef enum {
    HOME,
    BOARD,
    PAUSE,
    OPTIONS,
    PREFERENCES,
    CONTROLS,
    SETUP,
    CURRENT,
    CONFIRM,
    PROMOTE,
    WAITING,
    SEARCH,
    NOTICE,
    REVIEW
} View;
typedef enum {
    CONNECT,
    START_LOCAL,
    NEW_GAME,
    LIST,
    RESUME,
    OFFER,
    RESPOND,
    RESIGN,
    ABORT,
    CLAIM,
    RESTART,
    END_LOCAL,
    CONFIGURE,
    GUIDE,
    QUIT
} Action;
typedef struct {
    Action action;
    Icon icon;
    const char *label;
} MenuItem;
enum { THEME, TARGETS, AUTO_FLIP, SOUND, PROFILE, TEST };
enum { OPPONENT, CLOCK_TYPE, STRENGTH, SIDE, BEGIN };
#define THEME_COUNT 3

typedef struct {
    View view;
    int index, local, flipped, cursor, selected, request;
    uint64_t targets;
    unsigned int now, moved_at, hint_until, started;
    char hint[96];
    Action confirm;
    GameOptions options;
    int theme, show_targets, auto_flip, sound;
} UI;
extern UI ui;
int menu_items(const AppState *s, MenuItem *items);
void render(const AppState *s);
#endif
