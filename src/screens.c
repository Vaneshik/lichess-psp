#include "ui.h"
#include "version.h"
#include <stdio.h>
#include <string.h>

static const char *const color_names[3] = {"Random", "White", "Black"};
static const struct {
    const char *name;
    uint32_t light, dark;
} themes[THEME_COUNT] = {{"Jade", RGB(218, 231, 207), RGB(92, 149, 135)},
                         {"Walnut", RGB(249, 226, 189), RGB(175, 123, 86)},
                         {"Ocean", RGB(218, 232, 241), RGB(99, 138, 175)}};

static int button(int x, int y, Icon symbol, const char *label) {
    uint32_t color = symbol == CROSS    ? RGB(152, 206, 255)
                     : symbol == CIRCLE ? RED
                     : symbol == SQUARE ? RGB(241, 175, 221)
                                        : MINT;
    icon(x, y, symbol, color);
    text(x + 21, y, BODY, FG, label);
    return x + 21 + width(BODY, label) + 18;
}
static void keycap(int x, int y, const char *key, const char *label) {
    int w = width(SMALL, key) + 8;
    box(x, y, w, 16, LINE);
    text(x + 4, y + 1, SMALL, FG, key);
    text(x + w + 6, y, BODY, MUTED, label);
}
static void heading(const char *title) {
    text(22, 16, TITLE, FG, title);
}
static void action_row(int x, int y, int w, Icon symbol, const char *label, int focus) {
    if (focus)
        box(x, y, w, 28, MINT);
    icon(x + 10, y + 6, symbol, focus ? BG : MUTED);
    text(x + 35, y + 5, ITEM, focus ? BG : FG, label);
    if (focus)
        icon(x + w - 24, y + 6, NEXT, BG);
}
static void option_row(int x, int y, int w, const char *name, const char *value, int focus) {
    if (focus)
        box(x, y, w, 28, MINT);
    text(x + 9, y + 6, BODY, focus ? BG : MUTED, name);
    right(x + w - 10, y + 5, ITEM, focus ? BG : FG, value);
}

int menu_items(const AppState *s, MenuItem *items) {
    int n = 0;
    if (ui.view == PAUSE) {
        items[n++] = (MenuItem){RESUME, PLAY, "Resume"};
        if (ui.local) {
            items[n++] = (MenuItem){RESTART, PLUS, "Restart game"};
            items[n++] = (MenuItem){END_LOCAL, FLAG, "End game"};
        } else {
            items[n++] = (MenuItem){LIST, GAMES, "Current games"};
            if (s->live) {
                if (s->pos.draw_offer && s->pos.draw_offer != s->current.color)
                    items[n++] = (MenuItem){RESPOND, DRAW, "Reply to draw"};
                else if (claim_available(s, ui.now))
                    items[n++] = (MenuItem){CLAIM, FLAG, "Claim result"};
                else if (s->pos.ply >= 2 && !s->pos.draw_offer && !s->pos.ai)
                    items[n++] = (MenuItem){OFFER, DRAW, "Offer draw"};
                items[n++] = s->pos.ply < 2 ? (MenuItem){ABORT, FLAG, "Abort game"}
                                            : (MenuItem){RESIGN, FLAG, "Resign"};
            }
        }
    } else {
        if (s->connected) {
            items[n++] = (MenuItem){NEW_GAME, PLUS, "New game"};
            items[n++] = (MenuItem){LIST, GAMES, "Current games"};
        } else
            items[n++] = (MenuItem){CONNECT, ONLINE,
                                    access_token[0] ? "Connect to Lichess" : "Set up Lichess"};
        items[n++] = (MenuItem){START_LOCAL, LOCAL, "Pass & play"};
    }
    items[n++] = (MenuItem){CONFIGURE, SETTINGS, "Settings"};
    items[n++] = (MenuItem){GUIDE, HELP, "Controls"};
    items[n++] = (MenuItem){QUIT, EXIT, "Exit to XMB"};
    return n;
}
static void menu(const AppState *s) {
    int home = ui.view == HOME;
    if (home) {
        background();
        text(21, 12, DISPLAY, FG, "lichess");
        int x = 30 + width(DISPLAY, "lichess");
        box(x, 23, 35, 17, MINT);
        text(x + 6, 25, SMALL, BG, "PSP");
        if (s->connected) {
            icon(22, 48, WIFI, MINT);
            fit(44, 48, 188, BODY, MINT, s->account);
        } else
            text(22, 48, BODY, MUTED, "Online and local chess");
    } else {
        text(267, 13, TITLE, FG, "Game menu");
    }
    MenuItem items[8];
    int count = menu_items(s, items);
    int top = home ? 74 : 42;
    int spacing = home && count == 5 ? 32 : 28;
    for (int i = 0; i < count; ++i)
        action_row(home ? 18 : 264, top + i * spacing, home ? 212 : 204, items[i].icon,
                   items[i].label, i == ui.index);
    if (home) {
        button(22, 246, CROSS, "Choose");
        right(228, 248, SMALL, MUTED, "v" APP_VERSION);
    } else {
        int x = button(267, 245, CROSS, "Choose");
        button(x, 245, CIRCLE, "Resume");
    }
}
static void setup(void) {
    background();
    heading("Set up Lichess");
    const char *steps[] = {
        "At lichess.org/account/oauth/token create a token with board:play access.",
        "On your memory card, copy config.example.ini to config.ini beside EBOOT.PBP.",
        "Paste the token after token = and restart Lichess PSP."};
    for (int i = 0; i < 3; ++i) {
        char number[2] = {(char)('1' + i), 0};
        int y = 55 + i * 60;
        box(21, y, 19, 19, MINT);
        text(27, y + 2, BODY, BG, number);
        wrap(48, y, 208, 3, FG, steps[i]);
    }
    int x = button(22, 245, CIRCLE, "Back");
    button(x, 245, TRIANGLE, "Test Wi-Fi");
}
static void controls(void) {
    rect(0, 0, 480, 272, BG);
    heading("Controls");
    right(458, 21, SMALL, MINT, "LICHESS PSP");
    const char *names[] = {"D-pad", "Cross", "Circle", "START", "SELECT", "Square", "Triangle"};
    const char *actions[] = {"Move the cursor or change an option",
                             "Choose a piece, then its destination",
                             "Deselect, go back or cancel a search",
                             "Game menu",
                             "Flip the board",
                             "Refresh current online games",
                             "Reply to a draw offer or claim a result"};
    for (int i = 0; i < 7; ++i) {
        int y = 50 + i * 21;
        if (i == 1 || i == 2 || i >= 5)
            icon(22, y, i == 1 ? CROSS : i == 2 ? CIRCLE : i == 5 ? SQUARE : TRIANGLE, MINT);
        text(44, y, BODY, MINT, names[i]);
        text(135, y, BODY, FG, actions[i]);
    }
    rect(22, 203, 436, 1, LINE);
    wrap(22, 210, 436, 2, MUTED,
         "Castle by moving the king two squares. On the last rank, pick a promotion piece with "
         "Up/Down and press Cross.");
    button(22, 248, CIRCLE, "Back");
}
static void options(void) {
    const GameOptions *o = &ui.options;
    int ai = o->opponent == OPPONENT_AI;
    background();
    heading("New game");
    const ClockPreset *clock = &clock_presets[o->clock];
    char info[64], level[16];
    if (clock->increment)
        snprintf(info, sizeof(info), "%d min  +  %d sec per move", clock->minutes,
                 clock->increment);
    else
        snprintf(info, sizeof(info), "%d min  /  No increment", clock->minutes);
    snprintf(level, sizeof(level), "%d / 8", o->level);
    text(22, 47, BODY, MUTED, info);
    const char *names[] = {"Opponent", "Clock", ai ? "AI level" : "Mode", "Color"};
    const char *values[] = {ai ? "Lichess AI" : "Random player", clock->label,
                            ai         ? level
                            : o->rated ? "Rated"
                                       : "Casual",
                            color_names[o->color]};
    for (int i = 0; i < 4; ++i)
        option_row(18, 74 + i * 31, 228, names[i], values[i], i == ui.index);
    action_row(18, 204, 228, PLAY, "Start game", ui.index == BEGIN);
    int x = button(22, 246, ARROWS, "Change");
    x = button(x, 246, CROSS, "Select");
    button(x, 246, CIRCLE, "Back");
}
static void settings(const AppState *s) {
    text(267, 12, TITLE, FG, "Settings");
    char profile[12];
    snprintf(profile, sizeof(profile), "%d", wifi_profile);
    const char *names[] = {"Board", "Legal moves", "Auto-flip", "Sound", "Wi-Fi profile"};
    const char *values[] = {themes[ui.theme].name, ui.show_targets ? "On" : "Off",
                            ui.auto_flip ? "On" : "Off", ui.sound ? "On" : "Off", profile};
    int playing = s->pos.valid && !s->pos.ended;
    for (int i = 0; i < (playing ? PROFILE : TEST); ++i)
        option_row(264, 44 + i * 30, 204, names[i], values[i], i == ui.index);
    if (!playing)
        action_row(264, 194, 204, WIFI, "Test Wi-Fi / HTTPS", ui.index == TEST);
    if (ui.index == AUTO_FLIP)
        text(267, 224, SMALL, MUTED, "PASS & PLAY ONLY");
    int x = ui.index == TEST ? button(267, 245, CROSS, "Test") : button(267, 245, ARROWS, "Change");
    button(x, 245, CIRCLE, "Back");
}
static void current_games(const AppState *s) {
    rect(0, 0, 480, 272, BG);
    heading("Current games");
    fit(282, 22, 174, BODY, MINT, s->account);
    for (int i = 0; i < s->game_count; ++i) {
        const Game *g = &s->games[i];
        int focus = i == ui.index, y = 47 + 23 * i;
        uint32_t ink = focus ? BG : FG;
        if (focus)
            box(17, y, 446, 23, MINT);
        rect(27, y + 6, 11, 11, LINE);
        rect(28, y + 7, 9, 9, g->color == 'w' ? FG : BG);
        fit(47, y + 4, 192, BODY, ink, g->opponent);
        text(248, y + 4, BODY,
             focus        ? BG
             : g->my_turn ? MINT
                          : MUTED,
             g->my_turn ? "Your move" : "Waiting");
        if (g->seconds_left >= 0) {
            char time[24];
            snprintf(time, sizeof(time), "%d:%02d", g->seconds_left / 60, g->seconds_left % 60);
            right(423, y + 4, BODY, ink, time);
        }
        if (focus)
            icon(437, y + 3, NEXT, BG);
    }
    if (!s->game_count) {
        text(22, 98, TITLE, FG, "No games in progress");
        text(22, 133, BODY, MUTED, "Start a new game or refresh the list.");
    }
    int x = button(22, 245, CROSS, s->game_count ? "Open" : "New game");
    x = button(x, 245, SQUARE, "Refresh");
    button(x, 245, CIRCLE, "Back");
}
static void confirmation(const AppState *s) {
    const char *title = "", *description = "", *accept = "Confirm";
    char summary[120];
    switch (ui.confirm) {
    case NEW_GAME: {
        const GameOptions *o = &ui.options;
        int ai = o->opponent == OPPONENT_AI;
        title = ai ? "Play Lichess AI?" : "Find an opponent?";
        if (ai)
            snprintf(summary, sizeof(summary), "Level %d of 8\nClock  %s\nColor  %s", o->level,
                     clock_presets[o->clock].label, color_names[o->color]);
        else
            snprintf(summary, sizeof(summary), "%s game\nClock  %s\nColor  %s",
                     o->rated ? "Rated" : "Casual", clock_presets[o->clock].label,
                     color_names[o->color]);
        description = summary;
        accept = ai ? "Play" : "Search";
        break;
    }
    case OFFER:
        title = "Offer a draw?";
        description =
            "The game ends in a draw if your opponent accepts or has already offered one.";
        accept = "Offer draw";
        break;
    case RESPOND:
        title = "Draw offered";
        description =
            "Your opponent offered a draw. Accept to end the game, or decline to keep playing.";
        accept = "Accept";
        break;
    case CLAIM:
        title = "Opponent left";
        description = "Claim a win or a draw on Lichess. You can also keep waiting.";
        accept = "Win";
        break;
    case ABORT:
        title = "Abort game?";
        description = "End this game on Lichess before both sides have moved.";
        accept = "Abort";
        break;
    case RESIGN:
        title = "Resign game?";
        description = "Your opponent will win this game on Lichess.";
        accept = "Resign";
        break;
    case END_LOCAL:
        title = "End local game?";
        description = "Return to the main menu. This position will be lost.";
        accept = "End game";
        break;
    case RESTART:
        title = "Restart game?";
        description = "Start over with a fresh board. This position will be lost.";
        accept = "Restart";
        break;
    case QUIT:
        title = "Exit to XMB?";
        description = ui.local ? "This local game will be lost."
                      : s->pos.valid && !s->pos.ended
                          ? "Your online game will continue. The clock will keep running."
                          : "Close Lichess PSP.";
        accept = "Exit";
        break;
    default:
        break;
    }
    int full = ui.confirm == NEW_GAME || !s->pos.valid || s->pos.ended;
    int x = full ? 22 : 267;
    if (full)
        background();
    text(x, 32, SMALL, MINT, ui.confirm == NEW_GAME ? "STANDARD CHESS" : "LICHESS PSP");
    text(x, 58, TITLE, FG, title);
    wrap(x, 99, full ? 222 : 197, 5, FG, description);
    if (ui.confirm == NEW_GAME && ui.options.opponent == OPPONENT_HUMAN)
        wrap(x, 170, 223, 3, ui.options.rated ? GOLD : MUTED,
             ui.options.rated ? "This game counts toward your Lichess rating."
                              : "Circle cancels matchmaking.");
    button(x, 208, CROSS, accept);
    if (ui.confirm == RESPOND)
        button(x + 93, 208, SQUARE, "Decline");
    if (ui.confirm == CLAIM)
        button(x + 93, 208, SQUARE, "Draw");
    button(x, 236, CIRCLE, ui.confirm == RESPOND || ui.confirm == CLAIM ? "Later" : "Cancel");
}
static int rate_limit(const AppState *s) {
    int delta = (int)(s->cooldown_until - ui.now);
    return s->cooldown_until && delta > 0 ? (delta + 999) / 1000 : 0;
}
static void network_status(const AppState *s) {
    background();
    char buf[64];
    unsigned int elapsed = (ui.now - ui.started) / 1000;
    if (ui.view == NOTICE) {
        heading("Lichess PSP");
        wrap(22, 70, 226, 7, FG, ui.hint);
        if (rate_limit(s)) {
            snprintf(buf, sizeof(buf), "Try again in %d s", rate_limit(s));
            text(22, 203, ITEM, GOLD, buf);
        }
        button(22, 245, CIRCLE, "Back");
        return;
    }
    int search = ui.view == SEARCH;
    const char *title = "Opening game";
    if (search)
        title = "Finding a player";
    else if (ui.view == WAITING) {
        switch (ui.request) {
        case CMD_CONNECT:
            title = "Signing in";
            break;
        case CMD_LIST:
            title = "Loading games";
            break;
        case CMD_DIAGNOSTIC:
            title = "Testing Wi-Fi";
            break;
        case CMD_NEW_GAME:
            title = "Starting game";
            break;
        case CMD_CANCEL_SEARCH:
            title = "Cancelling search";
            break;
        }
    }
    heading(title);
    if (search) {
        snprintf(buf, sizeof(buf), "%s  /  %s  /  %s", clock_presets[ui.options.clock].label,
                 ui.options.rated ? "Rated" : "Casual", color_names[ui.options.color]);
        text(22, 52, ITEM, FG, buf);
    }
    snprintf(buf, sizeof(buf), "%02u:%02u", elapsed / 60, elapsed % 60);
    text(22, 91, DISPLAY, MINT, buf);
    rect(22, 134, 212, 3, LINE);
    int offset = (ui.now / 6) % 320;
    rect(22 + (offset <= 160 ? offset : 320 - offset), 134, 52, 3, MINT);
    wrap(22, 151, 221, 4, FG, s->message);
    if (s->request_active) {
        snprintf(buf, sizeof(buf), "%.23s  %us", s->request_phase,
                 (ui.now - s->request_started) / 1000);
        text(22, 213, BODY, MUTED, buf);
    }
    if (search || s->request_cancelable)
        button(22, 245, CIRCLE, search ? "Cancel search" : "Cancel");
    else if (ui.view == BOARD)
        button(22, 245, SQUARE, "Current games");
}
static int square_of(const char *move) {
    return (move[1] - '1') * 8 + move[0] - 'a';
}
static int board_x(int sq) {
    return 13 + (ui.flipped ? 7 - sq % 8 : sq % 8) * 30;
}
static int board_y(int sq) {
    return 8 + (ui.flipped ? sq / 8 : 7 - sq / 8) * 30;
}
static void board(const Position *p) {
    rect(0, 0, 480, 272, BG);
    int last_from = p->last[0] ? square_of(p->last) : -1;
    int last_to = p->last[0] ? square_of(p->last + 2) : -1;
    unsigned int elapsed = ui.now - ui.moved_at;
    int moving = last_to >= 0 && ui.moved_at && elapsed < 125;
    char checked = position_check(p, p->turn) ? (p->turn == 'w' ? 'K' : 'k') : 0;
    for (int sq = 0; sq < 64; ++sq) {
        int x = board_x(sq), y = board_y(sq), light = (sq / 8 + sq % 8) % 2;
        uint32_t tile = light ? themes[ui.theme].light : themes[ui.theme].dark;
        if (sq == last_from || sq == last_to)
            tile = light ? RGB(246, 232, 150) : RGB(184, 188, 94);
        if (sq == ui.selected)
            tile = GOLD;
        if (p->board[sq] == checked)
            tile = RED;
        rect(x, y, 30, 30, tile);
        if (p->board[sq] != '.' && !(moving && sq == last_to))
            piece(x + 1, y + 1, p->board[sq]);
        if (ui.show_targets && (ui.targets & (UINT64_C(1) << sq))) {
            uint32_t marker = light ? RGB(83, 115, 107) : RGB(38, 75, 76);
            if (p->board[sq] == '.') {
                box(x + 11, y + 11, 8, 8, marker);
            } else {
                for (int corner = 0; corner < 4; ++corner) {
                    int left = (corner & 1) == 0, top = (corner & 2) == 0;
                    rect(x + (left ? 0 : 23), y + (top ? 0 : 27), 7, 3, marker);
                    rect(x + (left ? 0 : 27), y + (top ? 0 : 23), 3, 7, marker);
                }
            }
        }
        if (ui.view == BOARD && !p->ended && sq == ui.cursor) {
            outline(x, y, 30, 30, BG);
            outline(x + 1, y + 1, 28, 28, GOLD);
        }
    }
    if (moving) {
        int t = (125 - (int)elapsed) * (125 - (int)elapsed);
        int x = board_x(last_to), y = board_y(last_to);
        piece(1 + x + (board_x(last_from) - x) * t / 15625,
              1 + y + (board_y(last_from) - y) * t / 15625, p->board[last_to]);
    }
    for (int i = 0; i < 8; ++i) {
        char label[2] = {(char)((ui.flipped ? 'h' : 'a') + (ui.flipped ? -i : i)), 0};
        text(25 + i * 30, 251, SMALL, MUTED, label);
        label[0] = (char)((ui.flipped ? '1' : '8') + (ui.flipped ? i : -i));
        text(3, 16 + i * 30, SMALL, MUTED, label);
    }
}
static void player_card(const AppState *s, char side, int y) {
    const Position *p = &s->pos;
    int white = side == 'w', active = side == p->turn;
    uint32_t bg = active ? RGB(31, 65, 69) : PANEL;
    box(265, y, 203, 61, bg);
    if (active)
        rect(265, y + 5, 3, 51, MINT);
    if (ui.local) {
        piece(276, y + 16, white ? 'K' : 'k');
        text(314, y + 9, SMALL, active ? MINT : MUTED, white ? "PLAYER 1" : "PLAYER 2");
        text(313, y + 26, TITLE, FG, white ? "White" : "Black");
        return;
    }
    int rating = white ? p->white_rating : p->black_rating;
    char buf[32];
    fit(276, y + 5, rating ? 140 : 182, BODY, FG, white ? p->white : p->black);
    if (rating) {
        snprintf(buf, sizeof(buf), "%d", rating);
        right(457, y + 6, BODY, MUTED, buf);
    }
    rect(277, y + 36, 11, 11, MUTED);
    rect(278, y + 37, 9, 9, white ? FG : BG);
    text(295, y + 35, SMALL, side == s->current.color ? MINT : MUTED,
         side == s->current.color ? "YOU"
         : white                  ? "WHITE"
                                  : "BLACK");
    int ms = white ? p->wtime : p->btime;
    int ticking = active && p->expiration_ms <= 0 && p->ply >= 2 && s->live;
    unsigned int age = ticking ? ui.now - s->clock_at : 0;
    unsigned int left = ms > 0 && (unsigned int)ms > age ? (unsigned int)ms - age : 0;
    if (ms < 0)
        strcpy(buf, "--:--");
    else if (left < 10000)
        snprintf(buf, sizeof(buf), "0:%02u.%u", left / 1000, (left % 1000) / 100);
    else {
        unsigned int seconds = (left + 999) / 1000;
        snprintf(buf, sizeof(buf), "%02u:%02u", seconds / 60, seconds % 60);
    }
    right(456, y + 23, width(DISPLAY, buf) > 117 ? TITLE : DISPLAY,
          active && ms >= 0 && left < 30000 ? RED
          : active                          ? MINT
                                            : FG,
          buf);
}
static const char *reason(const char *status) {
    if (!strcmp(status, "mate"))
        return "Checkmate";
    if (!strcmp(status, "resign"))
        return "Resignation";
    if (!strcmp(status, "stalemate"))
        return "Stalemate";
    if (!strcmp(status, "timeout"))
        return "Player left the game";
    if (!strcmp(status, "outoftime"))
        return "Time ran out";
    if (!strcmp(status, "draw"))
        return "1/2 - 1/2";
    if (!strcmp(status, "aborted"))
        return "Aborted";
    if (!strcmp(status, "noStart"))
        return "First move not played";
    if (!strcmp(status, "repetition"))
        return "Threefold repetition";
    if (!strcmp(status, "fiftyMoves"))
        return "50-move rule";
    if (!strncmp(status, "insufficientMaterial", 20))
        return "Insufficient material";
    if (!strcmp(status, "cheat"))
        return "Fair play ruling";
    return "Game over";
}
static void result(const AppState *s) {
    const Position *p = &s->pos;
    int no_score = !strcmp(p->reason, "aborted") || !strcmp(p->reason, "noStart") ||
                   !strcmp(p->reason, "unknownFinish");
    const char *title = no_score     ? "Game over"
                        : !p->winner ? "Draw"
                        : ui.local   ? (p->winner == 'w' ? "White wins" : "Black wins")
                        : p->winner == s->current.color ? "Victory"
                                                        : "Defeat";
    text(268, 18, SMALL, MINT, "FINAL POSITION");
    text(267, 41, DISPLAY, FG, title);
    text(268, 83, ITEM, GOLD, reason(p->reason));
    if (!no_score) {
        box(265, 120, 203, 54, PANEL);
        fit(277, 128, 138, BODY, FG, p->white);
        fit(277, 150, 138, BODY, FG, p->black);
        right(456, 126, ITEM, FG, p->winner == 'w' ? "1" : p->winner ? "0" : "1/2");
        right(456, 148, ITEM, FG, p->winner == 'b' ? "1" : p->winner ? "0" : "1/2");
    }
    if (p->ply && p->ply <= REVIEW_PLIES)
        keycap(268, 183, "L / R", "Review moves");
    button(268, 211, CROSS, ui.local ? "Play again" : "New game");
    button(268, 238, CIRCLE, "Main menu");
}
static void review(const Position *game) {
    Position frame = {0};
    if (!position_review(game, ui.index, &frame))
        return;
    board(&frame);
    text(267, 11, TITLE, FG, "Review");
    char buf[32];
    snprintf(buf, sizeof(buf), "%d / %d", ui.index, game->ply);
    right(466, 16, BODY, MINT, buf);
    text(308, 47, SMALL, MUTED, "WHITE");
    text(392, 47, SMALL, MUTED, "BLACK");
    /* A custom starting FEN may begin with Black, or at a later move number. */
    int start = (game->fullmove - 1) * 2 + (game->turn == 'b') - game->ply;
    int first = (start + ui.index - 1) / 2 - 3;
    if (first < start / 2)
        first = start / 2;
    for (int row = 0; row < 7; ++row) {
        int move = first + row, y = 66 + row * 21;
        if (2 * move >= start + game->ply)
            break;
        snprintf(buf, sizeof(buf), "%d.", move + 1);
        right(298, y + 1, BODY, MUTED, buf);
        for (int side = 0; side < 2; ++side) {
            int i = move * 2 + side - start, x = 308 + side * 84;
            if (i < 0 || i >= game->ply)
                continue;
            int current = i + 1 == ui.index;
            if (current)
                box(x - 5, y - 1, 72, 20, MINT);
            text(x, y, ITEM, current ? BG : FG, game->moves[i]);
        }
    }
    keycap(268, 219, "L / R", "Step");
    button(365, 219, CIRCLE, "Result");
    text(268, 245, BODY, MUTED, "Up / Down   First / Last");
}
static void game(const AppState *s) {
    const Position *p = &s->pos;
    if (p->ended) {
        result(s);
        return;
    }
    char info[64];
    icon(267, 7, ui.local ? LOCAL : WIFI, ui.local || s->live ? MINT : GOLD);
    if (ui.local)
        strcpy(info, "Pass & play");
    else if (p->initial_ms > 0)
        snprintf(info, sizeof(info), "%d+%d  %s", p->initial_ms / 60000, p->increment_ms / 1000,
                 p->rated ? "Rated" : "Casual");
    else
        strcpy(info, p->rated ? "Rated" : "Casual");
    text(289, 7, BODY, FG, info);
    snprintf(info, sizeof(info), "Move %d", p->fullmove);
    right(468, 8, BODY, MUTED, info);
    player_card(s, ui.flipped ? 'w' : 'b', 30);
    player_card(s, ui.flipped ? 'b' : 'w', 150);
    const char *status = ui.local ? (p->turn == 'w' ? "White to move" : "Black to move")
                         : p->turn == s->current.color ? "Your move"
                                                       : "Opponent's move";
    uint32_t color = MINT;
    info[0] = 0;
    if (p->last[0])
        snprintf(info, sizeof(info), "Last move   %.2s - %.2s%s", p->last, p->last + 2,
                 p->last + 4);
    if (ui.selected >= 0) {
        status = "Choose destination";
        if (ui.selected == ui.cursor)
            snprintf(info, sizeof(info), "Selected   %c%d", 'a' + ui.selected % 8,
                     1 + ui.selected / 8);
        else
            snprintf(info, sizeof(info), "%c%d  to  %c%d", 'a' + ui.selected % 8,
                     1 + ui.selected / 8, 'a' + ui.cursor % 8, 1 + ui.cursor / 8);
    }
    if (!ui.local && rate_limit(s)) {
        status = "Rate limited";
        snprintf(info, sizeof(info), "Try again in %d s", rate_limit(s));
        color = GOLD;
    } else if (!ui.local && !s->live) {
        status = "Reconnecting...";
        snprintf(info, sizeof(info), "%.63s", s->message);
        color = GOLD;
    } else if (!ui.local && (s->busy || s->pending)) {
        status = "Waiting for Lichess";
        strcpy(info, "Confirming your action...");
    } else if (ui.hint_until && (int)(ui.hint_until - ui.now) > 0) {
        wrap(267, 101, 200, 3, GOLD, ui.hint);
        status = NULL;
    } else if (!ui.local && s->message[0]) {
        wrap(267, 101, 200, 3, GOLD, s->message);
        status = NULL;
    } else if (p->draw_offer && p->draw_offer != s->current.color) {
        status = "Draw offered";
        color = GOLD;
        strcpy(info, "Triangle to respond");
    } else if (p->opponent_gone && ui.selected < 0) {
        if (claim_available(s, ui.now)) {
            status = "Opponent left";
            color = GOLD;
            strcpy(info, "Triangle to claim a result");
        } else if (p->claim_seconds >= 0)
            snprintf(info, sizeof(info), "Opponent left. Claim in %u s",
                     (unsigned int)p->claim_seconds - (ui.now - s->presence_at) / 1000);
        else
            strcpy(info, "Opponent disconnected");
    } else if (p->draw_offer) {
        strcpy(info, "Draw offer sent");
    } else if (p->expiration_ms > 0) {
        unsigned int elapsed = ui.now - s->clock_at;
        unsigned int left = (unsigned int)p->expiration_ms;
        snprintf(info, sizeof(info), "First move in %u s",
                 elapsed < left ? (left - elapsed + 999) / 1000 : 0);
    } else if (position_check(p, p->turn)) {
        color = RED;
        strcpy(info, "Check");
    }
    if (status) {
        text(268, 98, ITEM, color, status);
        fit(268, 121, 197, BODY, MUTED, info);
    }
    int x = button(267, 220, CROSS, ui.selected >= 0 ? "Move" : "Select");
    button(x, 220, CIRCLE, "Cancel");
    keycap(267, 244, "START", "Menu");
    keycap(372, 244, "SELECT", "Flip");
}
static void promote(const Position *p) {
    text(267, 17, TITLE, FG, "Promote pawn");
    const char *names[] = {"Queen", "Rook", "Bishop", "Knight"};
    for (int i = 0; i < 4; ++i) {
        int y = 55 + i * 39, focus = i == ui.index;
        if (focus)
            box(264, y, 203, 34, MINT);
        piece(275, y + 3, p->turn == 'w' ? "QRBN"[i] : "qrbn"[i]);
        text(315, y + 8, ITEM, focus ? BG : FG, names[i]);
    }
    int x = button(267, 245, CROSS, "Choose");
    button(x, 245, CIRCLE, "Cancel");
}
void render(const AppState *s) {
    switch (ui.view) {
    case HOME:
        menu(s);
        break;
    case SETUP:
        setup();
        break;
    case CONTROLS:
        controls();
        break;
    case CURRENT:
        current_games(s);
        break;
    case OPTIONS:
        options();
        break;
    case REVIEW:
        review(&s->pos);
        break;
    case WAITING:
    case SEARCH:
    case NOTICE:
        network_status(s);
        break;
    case PREFERENCES:
        if (!s->pos.valid || s->pos.ended) {
            Position preview = {0};
            position_fen(&preview, "startpos");
            board(&preview);
        } else
            board(&s->pos);
        settings(s);
        break;
    case CONFIRM:
        if (s->pos.valid && !s->pos.ended)
            board(&s->pos);
        confirmation(s);
        break;
    case BOARD:
    case PAUSE:
    case PROMOTE:
        if (!s->pos.valid) {
            network_status(s);
            break;
        }
        board(&s->pos);
        if (ui.view == PAUSE)
            menu(s);
        else if (ui.view == PROMOTE)
            promote(&s->pos);
        else
            game(s);
        break;
    }
}
