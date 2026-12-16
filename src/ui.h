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
    ABOUT,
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
    SIGN_OUT,
    START_LOCAL,
    NEW_GAME,
    PLAY_AI,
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
    CHANGE_LANGUAGE,
    CHECK_NETWORK,
    FILE_LOGIN,
    INFO,
    GUIDE,
    QUIT
} Action;
typedef struct {
    Action action;
    Icon icon;
    const char *label;
} MenuItem;
enum { THEME, TARGETS, AUTO_FLIP, SOUND, PROFILE };
enum { CLOCK_TYPE, STRENGTH, SIDE };
enum { TAB_SETTINGS, TAB_GAME, TAB_NETWORK, TAB_HELP, TAB_COUNT };
#define THEME_COUNT 3

typedef struct {
    View view;
    int index, local, flipped, cursor, selected, request;
    uint64_t targets;
    unsigned int now, moved_at, hint_until, started;
    char hint[192];
    Action confirm;
    GameOptions options;
    int theme, show_targets, auto_flip, sound, circle_confirm, twelve_hour;
    int tab, tab_step, row_step;
    unsigned int menu_at;
} UI;
extern UI ui;
int menu_items(const AppState *s, MenuItem *items);
void render(const AppState *s);
#endif
