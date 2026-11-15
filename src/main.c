#include "app.h"
#include "version.h"
#include <ctype.h>
#include <pspctrl.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <psppower.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

PSP_MODULE_INFO("PSP Lichess", 0, 0, 6);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER);
/* Leave real user-partition memory for Sony network PRXs, pools and threads. */
PSP_HEAP_SIZE_KB(10 * 1024);
PSP_MAIN_THREAD_STACK_SIZE_KB(128);

#define RGB(r, g, b) ((unsigned int)((r) | ((g) << 8) | ((b) << 16) | 0xff000000))
#define BG RGB(19, 27, 32)
#define FG RGB(226, 234, 232)
#define MUTED RGB(142, 161, 164)
#define ACCENT RGB(107, 210, 166)
#define GOLD RGB(246, 197, 92)
/* Compose in cached RAM: repeated tiny uncached VRAM writes are slow on hardware. */
static u32 canvas[512 * 272] __attribute__((aligned(64)));
static u32 *fb = canvas;
/* pspDebugScreenInit displays buffer 0; start by drawing into buffer 1. */
static int frame = 1;
static int flipped, cursor = 12, selected = -1, view = 1, menu_index;
static int promotion, promotion_to, promotion_choice, confirm_action, wait_list;
static int observed_revision = -1, last_live_ply = -1;
static char observed_game[16];
static GameOptions new_options = {OPPONENT_HUMAN, 0, 0, 1, 0};
static char local_message[80];
static unsigned int local_until;
static unsigned int milliseconds(void) {
    return (unsigned int)(sceKernelGetSystemTimeWide() / 1000);
}
static void hint(const char *s) {
    snprintf(local_message, sizeof(local_message), "%s", s);
    local_until = milliseconds() + 4000;
}
static int exit_callback(int a, int b, void *c) {
    (void)a;
    (void)b;
    (void)c;
    running = 0;
    sceKernelExitGame();
    return 0;
}
static int callbacks(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    int cb = sceKernelCreateCallback("exit", exit_callback, NULL);
    sceKernelRegisterExitCallback(cb);
    sceKernelSleepThreadCB();
    return 0;
}
static void rect(int x, int y, int w, int h, unsigned int color) {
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
            fb[row * 512 + col] = color;
}
static void outline(int x, int y, int w, int h, unsigned int color) {
    rect(x, y, w, 2, color);
    rect(x, y + h - 2, w, 2, color);
    rect(x, y, 2, h, color);
    rect(x + w - 2, y, 2, h, color);
}
static void text(int x, int y, unsigned int color, const char *s) {
    for (; *s && x + 7 <= 480; ++s, x += 7)
        pspDebugScreenPutChar(x, y, color, (unsigned char)*s);
}
static void wrapped(int x, int y, unsigned int color, const char *s, int columns, int lines) {
    for (int line = 0; line < lines && *s; ++line) {
        char buf[64];
        int n = 0;
        while (s[n] && n < columns && s[n] != '\n')
            ++n;
        int cut = n;
        if (s[n] && s[n] != '\n')
            for (int k = n - 1; k > n / 2; --k)
                if (s[k] == ' ') {
                    cut = k;
                    break;
                }
        memcpy(buf, s, (size_t)cut);
        buf[cut] = 0;
        text(x, y + line * 12, color, buf);
        s += cut;
        while (*s == ' ' || *s == '\n')
            ++s;
    }
}
static const unsigned short sprites[6][12] = {
    {0x000, 0x060, 0x0f0, 0x0f0, 0x060, 0x060, 0x0f0, 0x1f8, 0x1f8, 0x3fc, 0x3fc, 0x000},
    {0x000, 0x110, 0x398, 0x3f8, 0x3f8, 0x1f0, 0x0e0, 0x0e0, 0x1f0, 0x3f8, 0x3f8, 0x000},
    {0x040, 0x0e0, 0x1f0, 0x1b0, 0x0e0, 0x0e0, 0x0e0, 0x1f0, 0x1f0, 0x3f8, 0x3f8, 0x000},
    {0x000, 0x2a8, 0x3f8, 0x3f8, 0x1f0, 0x1f0, 0x1f0, 0x1f0, 0x1f0, 0x3f8, 0x3f8, 0x000},
    {0x000, 0x248, 0x3f8, 0x1f0, 0x1f0, 0x0e0, 0x1f0, 0x1f0, 0x1f0, 0x3f8, 0x3f8, 0x000},
    {0x040, 0x0e0, 0x040, 0x1f0, 0x3f8, 0x1f0, 0x0e0, 0x0e0, 0x1f0, 0x3f8, 0x3f8, 0x000}};
static void piece(int x, int y, char c) {
    const char *kinds = "pnbrqk";
    const char *kind = strchr(kinds, tolower((unsigned char)c));
    if (!kind)
        return;
    int index = (int)(kind - kinds);
    unsigned int ink = isupper((unsigned char)c) ? RGB(249, 247, 225) : RGB(29, 39, 47);
    unsigned int edge = isupper((unsigned char)c) ? RGB(31, 44, 48) : RGB(216, 227, 216);
    for (int pass = 0; pass < 2; ++pass)
        for (int row = 0; row < 12; ++row)
            for (int col = 0; col < 12; ++col)
                if (sprites[index][row] & (1 << (11 - col)))
                    rect(x + 2 + col * 2 - (pass ? 0 : 1), y + 2 + row * 2 - (pass ? 0 : 1),
                         pass ? 2 : 4, pass ? 2 : 4, pass ? ink : edge);
}
static int display_square(int row, int col) {
    return flipped ? row * 8 + 7 - col : (7 - row) * 8 + col;
}
static void draw_board(const Position *p) {
    for (int row = 0; row < 8; ++row)
        for (int col = 0; col < 8; ++col) {
            int sq = display_square(row, col), x = 14 + col * 28, y = 24 + row * 28;
            unsigned int tile = (row + col) % 2 ? RGB(87, 125, 119) : RGB(192, 211, 193);
            if (p->last[0]) {
                int a = (p->last[1] - '1') * 8 + p->last[0] - 'a',
                    b = (p->last[3] - '1') * 8 + p->last[2] - 'a';
                if (sq == a || sq == b)
                    tile = (row + col) % 2 ? RGB(135, 153, 88) : RGB(208, 215, 137);
            }
            if (sq == selected)
                tile = RGB(218, 171, 77);
            rect(x, y, 28, 28, tile);
            if (p->board[sq] != '.')
                piece(x, y, p->board[sq]);
            if (sq == cursor)
                outline(x, y, 28, 28, GOLD);
        }
    for (int i = 0; i < 8; ++i) {
        char label[2] = {(char)((flipped ? 'h' : 'a') + (flipped ? -i : i)), 0};
        text(25 + i * 28, 252, MUTED, label);
        label[0] = (char)((flipped ? '1' : '8') + (flipped ? i : -i));
        text(3, 34 + i * 28, MUTED, label);
    }
}
static void clock_text(char *out, int ms, unsigned int age, int active) {
    if (ms < 0) {
        strcpy(out, "--:--");
        return;
    }
    long left = ms - (active ? (long)age : 0);
    if (left < 0)
        left = 0;
    long seconds = (left + 999) / 1000;
    snprintf(out, 16, "%02ld:%02ld", seconds / 60, seconds % 60);
}
static void draw_status(const AppState *s, const Position *p) {
    char buf[64];
    text(14, 8, ACCENT, "lichess / PSP");
    text(259, 8, MUTED, s->connected ? "DIRECT WI-FI / TLS" : "NATIVE CLIENT " APP_VERSION);
    text(254, 28, MUTED, "BLACK");
    text(254, 42, FG, p->black[0] ? p->black : "-");
    unsigned int age = milliseconds() - s->clock_at;
    clock_text(buf, p->btime, age, !p->ended && p->turn == 'b');
    text(254, 58, p->turn == 'b' ? GOLD : FG, buf);
    rect(254, 79, 210, 1, RGB(55, 73, 77));
    text(254, 91, MUTED, "WHITE");
    text(254, 105, FG, p->white[0] ? p->white : "-");
    clock_text(buf, p->wtime, age, !p->ended && p->turn == 'w');
    text(254, 121, p->turn == 'w' ? GOLD : FG, buf);
    if (!p->valid)
        strcpy(buf, s->connected ? "START / New game" : "Open menu to connect");
    else if (p->ended)
        snprintf(buf, sizeof(buf), "%s", p->status);
    else if (s->pending_move)
        strcpy(buf, "Waiting for server...");
    else
        snprintf(buf, sizeof(buf), "%s / move %d",
                 p->turn == s->current.color ? "Your turn" : "Opponent turn", p->ply / 2 + 1);
    text(254, 145, ACCENT, buf);
    const char *msg = (int)(milliseconds() - local_until) < 0 ? local_message : s->message;
    wrapped(254, 164, MUTED, msg, 30, 3);
    text(254, 210, FG, "X select / move   O cancel");
    text(254, 224, MUTED, "SELECT flip   [] games");
    text(254, 238, MUTED, "START menu");
    if (s->request_active) {
        snprintf(buf, sizeof(buf), "%.16s %us%s", s->request_phase,
                 (milliseconds() - s->request_started) / 1000,
                 s->request_cancelable ? " / O stop" : "");
        text(254, 254, GOLD, buf);
    } else if (s->busy)
        text(254, 254, GOLD, "Working...");
    else if (s->account[0]) {
        snprintf(buf, sizeof(buf), "@%.28s", s->account);
        text(254, 254, MUTED, buf);
    }
}
static void panel(const char *title) {
    rect(62, 24, 356, 224, RGB(24, 36, 43));
    outline(62, 24, 356, 224, RGB(71, 107, 106));
    text(80, 38, ACCENT, title);
}
static void draw_menu(const AppState *s) {
    if (view == 1) {
        panel("PSP LICHESS");
        char profile[64];
        snprintf(profile, sizeof(profile), "Wi-Fi profile: %d  (LEFT/RIGHT)", wifi_profile);
        const char *items[] = {s->connected ? "Current games / refresh" : "Connect to Lichess",
                               "New game",
                               "Return to board",
                               profile,
                               "Test Wi-Fi / HTTPS",
                               s->pos.ply < 2 ? "Abort current game" : "Resign current game",
                               "Exit to XMB"};
        for (int i = 0; i < 7; ++i) {
            if (i == menu_index)
                rect(75, 57 + i * 22, 330, 18, RGB(43, 68, 73));
            text(82, 62 + i * 22, i == menu_index ? GOLD : FG, items[i]);
        }
        text(82, 227, MUTED, "X choose / O close");
    } else if (view == 2) {
        panel("YOUR CURRENT GAMES");
        if (!s->game_count) {
            wrapped(80, 76, FG,
                    "No current games. Press START and choose New game to find an opponent or play "
                    "against Lichess AI.",
                    44, 5);
        }
        for (int i = 0; i < s->game_count; ++i) {
            char label[64];
            snprintf(label, sizeof(label), "%c  %-24.24s %s", s->games[i].color == 'w' ? 'W' : 'B',
                     s->games[i].opponent, s->games[i].id);
            if (i == menu_index)
                rect(75, 60 + i * 19, 330, 17, RGB(43, 68, 73));
            text(82, 65 + i * 19, i == menu_index ? GOLD : FG, label);
        }
        text(82, 226, MUTED, "X open / [] refresh / O back");
    } else if (view == 3) {
        panel("CONFIRM");
        char confirm[200];
        if (confirm_action == CMD_NEW_GAME)
            snprintf(
                confirm, sizeof(confirm), "%s %s, %s, %s. %s",
                new_options.opponent == OPPONENT_AI ? "Play Lichess AI?"
                                                    : "Find a random opponent?",
                clock_presets[new_options.clock].label, color_names[new_options.color],
                new_options.opponent == OPPONENT_HUMAN && new_options.rated ? "rated" : "casual",
                new_options.opponent == OPPONENT_HUMAN ? "Press O to cancel the search at any time."
                                                       : "AI strength is set in New game.");
        else
            snprintf(confirm, sizeof(confirm), "%s the current game on Lichess?",
                     confirm_action == CMD_ABORT ? "Abort" : "Resign");
        wrapped(82, 78, FG, confirm, 43, 7);
        text(82, 191, GOLD, "X confirm");
        text(82, 216, MUTED, "O cancel");
    } else if (view == 4) {
        panel("NEW GAME");
        char items[6][64];
        snprintf(items[0], 64, "Opponent: %s",
                 new_options.opponent == OPPONENT_AI ? "Lichess AI" : "Random player");
        snprintf(items[1], 64, "Clock: %s", clock_presets[new_options.clock].label);
        if (new_options.opponent == OPPONENT_AI)
            snprintf(items[2], 64, "AI level: %d / 8", new_options.level);
        else
            snprintf(items[2], 64, "Rated: %s", new_options.rated ? "yes" : "no (casual)");
        snprintf(items[3], 64, "Color: %s", color_names[new_options.color]);
        strcpy(items[4], "Start game");
        strcpy(items[5], "Back");
        for (int i = 0; i < 6; ++i) {
            if (i == menu_index)
                rect(75, 60 + i * 24, 330, 20, RGB(43, 68, 73));
            text(82, 65 + i * 24, i == menu_index ? GOLD : FG, items[i]);
        }
        text(82, 222, MUTED, "LEFT/RIGHT change / X choose / O back");
    } else if (view == 5) {
        panel("FINDING OPPONENT");
        wrapped(82, 78, FG, s->message, 43, 7);
        text(82, 193, ACCENT, "The game opens automatically.");
        text(82, 222, GOLD, "O cancel search");
    }
    if (promotion) {
        panel("PROMOTE PAWN");
        const char *names[] = {"Queen", "Rook", "Bishop", "Knight"};
        for (int i = 0; i < 4; ++i)
            text(90, 84 + i * 28, i == promotion_choice ? GOLD : FG, names[i]);
        text(82, 222, MUTED, "UP/DOWN choose / X send / O cancel");
    }
}
static void load_config(void) {
    FILE *f = fopen("config.ini", "rb");
    if (!f)
        return;
    char line[1200];
    while (fgets(line, sizeof(line), f)) {
        char *key = line;
        while (isspace((unsigned char)*key))
            ++key;
        if (*key == '#' || *key == ';')
            continue;
        char *value = strchr(key, '=');
        if (!value)
            continue;
        *value++ = 0;
        char *end = key + strlen(key);
        while (end > key && isspace((unsigned char)end[-1]))
            *--end = 0;
        while (isspace((unsigned char)*value))
            ++value;
        end = value + strlen(value);
        while (end > value && isspace((unsigned char)end[-1]))
            *--end = 0;
        if (!strcmp(key, "token") && strlen(value) < sizeof(access_token)) {
            int valid = 1;
            for (const char *p = value; *p; ++p)
                if (!isalnum((unsigned char)*p) && *p != '_')
                    valid = 0;
            if (valid && strcmp(value, "PASTE_YOUR_TOKEN_HERE"))
                strcpy(access_token, value);
        } else if (!strcmp(key, "wifi_profile")) {
            int n = atoi(value);
            if (n > 0 && n <= 100)
                wifi_profile = n;
        } else if (!strcmp(key, "diagnostics"))
            diagnostics = atoi(value) == 1;
    }
    memset(line, 0, sizeof(line));
    fclose(f);
}
static void send_move(const AppState *s, int to, char promo) {
    char move[6] = {(char)('a' + selected % 8),
                    (char)('1' + selected / 8),
                    (char)('a' + to % 8),
                    (char)('1' + to / 8),
                    promo,
                    0};
    if (!s->busy && !s->pending_move && submit(CMD_MOVE, 0, move)) {
        selected = -1;
        promotion = 0;
    }
}
static void input(unsigned int key, const AppState *s, const Position *p) {
    if (s->request_active && s->request_cancelable) {
        if (key & PSP_CTRL_CIRCLE)
            cancel_network_test();
        return;
    }
    if (s->searching) {
        if (key & PSP_CTRL_CIRCLE)
            submit(CMD_CANCEL_SEARCH, 0, NULL);
        return;
    }
    if (key & PSP_CTRL_START) {
        view = view == 1 ? 0 : 1;
        menu_index = 0;
        promotion = 0;
        selected = -1;
        return;
    }
    if (promotion) {
        if (key & PSP_CTRL_UP)
            promotion_choice = (promotion_choice + 3) % 4;
        if (key & PSP_CTRL_DOWN)
            promotion_choice = (promotion_choice + 1) % 4;
        if (key & PSP_CTRL_CIRCLE) {
            promotion = 0;
            selected = -1;
        }
        if (key & PSP_CTRL_CROSS)
            send_move(s, promotion_to, "qrbn"[promotion_choice]);
        return;
    }
    if (key & PSP_CTRL_SELECT) {
        flipped = !flipped;
        return;
    }
    if (key & PSP_CTRL_SQUARE) {
        if (s->connected && submit(CMD_LIST, 0, NULL)) {
            wait_list = 1;
            selected = -1;
        } else if (!s->connected)
            hint("Connect from START menu first");
        return;
    }
    if (view) {
        int count = view == 2 ? s->game_count : (view == 4 ? 6 : 7);
        if (key & PSP_CTRL_CIRCLE) {
            view = view == 1 ? 0 : 1;
            menu_index = 0;
            return;
        }
        if (view == 3) {
            if (key & PSP_CTRL_CROSS) {
                int ok = confirm_action == CMD_NEW_GAME ? submit_game(&new_options)
                                                        : submit(confirm_action, 0, NULL);
                if (ok) {
                    view = 0;
                    selected = -1;
                }
            }
            return;
        }
        if (count > 0) {
            if (key & PSP_CTRL_UP)
                menu_index = (menu_index + count - 1) % count;
            if (key & PSP_CTRL_DOWN)
                menu_index = (menu_index + 1) % count;
        }
        if (view == 4) {
            int change =
                (key & PSP_CTRL_LEFT) ? -1 : ((key & (PSP_CTRL_RIGHT | PSP_CTRL_CROSS)) ? 1 : 0);
            if (change) {
                if (menu_index == 0)
                    new_options.opponent ^= 1;
                if (menu_index == 1)
                    new_options.clock =
                        (new_options.clock + change + CLOCK_PRESET_COUNT) % CLOCK_PRESET_COUNT;
                if (menu_index == 2) {
                    if (new_options.opponent == OPPONENT_AI)
                        new_options.level = (new_options.level - 1 + change + 8) % 8 + 1;
                    else
                        new_options.rated ^= 1;
                }
                if (menu_index == 3)
                    new_options.color = (new_options.color + change + 3) % 3;
                if ((key & PSP_CTRL_CROSS) && menu_index == 4) {
                    confirm_action = CMD_NEW_GAME;
                    view = 3;
                }
                if ((key & PSP_CTRL_CROSS) && menu_index == 5) {
                    view = 1;
                    menu_index = 1;
                }
            }
            return;
        }
        if (view == 1 && menu_index == 3 && !s->busy) {
            if (key & PSP_CTRL_LEFT) {
                if (wifi_profile > 1)
                    --wifi_profile;
            }
            if (key & PSP_CTRL_RIGHT) {
                if (wifi_profile < 100)
                    ++wifi_profile;
            }
        }
        if (key & PSP_CTRL_CROSS) {
            if (view == 2) {
                if (count && submit(CMD_OPEN, menu_index, NULL)) {
                    view = 0;
                    flipped = s->games[menu_index].color == 'b';
                    cursor = flipped ? 52 : 12;
                    selected = -1;
                }
            } else
                switch (menu_index) {
                case 0:
                    if (submit(s->connected ? CMD_LIST : CMD_CONNECT, 0, NULL))
                        wait_list = 1;
                    break;
                case 1:
                    if (!s->connected)
                        hint("Connect to Lichess first");
                    else if (s->pos.valid && !s->pos.ended)
                        hint("Finish the current game first");
                    else {
                        view = 4;
                        menu_index = 0;
                    }
                    break;
                case 2:
                    view = 0;
                    break;
                case 4:
                    if (submit(CMD_DIAGNOSTIC, 0, NULL))
                        view = 0;
                    break;
                case 5:
                    if (s->pos.valid && !s->pos.ended) {
                        confirm_action = s->pos.ply < 2 ? CMD_ABORT : CMD_RESIGN;
                        view = 3;
                    } else
                        hint("No active game");
                    break;
                case 6:
                    running = 0;
                    break;
                default:
                    break;
                }
        }
        return;
    }
    int row = cursor / 8, col = cursor % 8, step = flipped ? -1 : 1;
    if (key & PSP_CTRL_LEFT)
        col -= step;
    if (key & PSP_CTRL_RIGHT)
        col += step;
    if (key & PSP_CTRL_UP)
        row += step;
    if (key & PSP_CTRL_DOWN)
        row -= step;
    if (row >= 0 && row < 8 && col >= 0 && col < 8)
        cursor = row * 8 + col;
    if (key & PSP_CTRL_CIRCLE)
        selected = -1;
    if (key & PSP_CTRL_CROSS) {
        if (!p->valid || p->ended) {
            hint("Open an active game from the menu");
            return;
        }
        if (s->busy || s->pending_move) {
            hint("Waiting for the server");
            return;
        }
        if (p->turn != s->current.color) {
            hint("Wait for your turn");
            return;
        }
        char piece_at = p->board[cursor];
        int own =
            piece_at != '.' && (isupper((unsigned char)piece_at) ? 'w' : 'b') == s->current.color;
        if (selected < 0 || own) {
            if (own)
                selected = cursor;
            return;
        }
        if (tolower((unsigned char)p->board[selected]) == 'p' &&
            (cursor / 8 == 0 || cursor / 8 == 7)) {
            promotion = 1;
            promotion_to = cursor;
            promotion_choice = 0;
        } else
            send_move(s, cursor, 0);
    }
}
int main(int argc, char **argv) {
    if (argc > 0 && argv[0]) {
        char path[512];
        snprintf(path, sizeof(path), "%s", argv[0]);
        char *slash = strrchr(path, '/');
        if (slash) {
            *slash = 0;
            chdir(path);
        }
    }
    SceUID cb = sceKernelCreateThread("callbacks", callbacks, 0x11, 4096, 0, NULL);
    if (cb >= 0)
        sceKernelStartThread(cb, 0, NULL);
    scePowerSetClockFrequency(333, 333, 166);
    pspDebugScreenInit();
    pspDebugScreenEnableBackColor(0);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
    load_config();
    network_start();
    state_lock();
    snprintf(app.message, sizeof(app.message), "%s",
             access_token[0] ? "START: connect to Lichess"
                             : "Add your board:play token to config.ini");
    state_unlock();
    Position placeholder;
    memset(&placeholder, 0, sizeof(placeholder));
    position_fen(&placeholder, "startpos");
    placeholder.valid = 0;
    placeholder.wtime = placeholder.btime = -1;
    unsigned int previous = 0, repeat_at = 0;
    while (running) {
        AppState snapshot;
        state_lock();
        snapshot = app;
        state_unlock();
        /* A failed connection must show its error, not an empty games dialog. */
        if (wait_list && !snapshot.busy) {
            wait_list = 0;
            view = snapshot.connected ? 2 : 0;
            menu_index = 0;
        }
        if (snapshot.revision != observed_revision) {
            observed_revision = snapshot.revision;
            if (snapshot.pos.ply != last_live_ply) {
                selected = -1;
                promotion = 0;
                last_live_ply = snapshot.pos.ply;
            }
        }
        if (snapshot.searching)
            view = 5;
        else if (view == 5)
            view = 0;
        if (strcmp(observed_game, snapshot.current.id)) {
            snprintf(observed_game, sizeof(observed_game), "%s", snapshot.current.id);
            flipped = snapshot.current.color == 'b';
            cursor = flipped ? 52 : 12;
            selected = -1;
            promotion = 0;
            view = 0;
        }
        const Position *p = snapshot.pos.valid ? &snapshot.pos : &placeholder;
        SceCtrlData pad;
        sceCtrlPeekBufferPositive(&pad, 1);
        unsigned int pressed = pad.Buttons & ~previous,
                     arrows = pad.Buttons &
                              (PSP_CTRL_UP | PSP_CTRL_DOWN | PSP_CTRL_LEFT | PSP_CTRL_RIGHT);
        if (arrows && !(pressed & arrows) && (int)(milliseconds() - repeat_at) >= 0) {
            pressed |= arrows;
            repeat_at = milliseconds() + 130;
        }
        if (pressed & arrows)
            repeat_at = milliseconds() + ((pad.Buttons & ~previous) & arrows ? 350 : 130);
        previous = pad.Buttons;
        input(pressed, &snapshot, p);
        void *present = (void *)(0x44000000u + (unsigned int)frame * 512 * 272 * 4);
        pspDebugScreenSetBase(fb);
        pspDebugScreenSetOffset(0);
        rect(0, 0, 480, 272, BG);
        draw_board(p);
        draw_status(&snapshot, p);
        draw_menu(&snapshot);
        memcpy(present, canvas, sizeof(canvas));
        __asm__ volatile("sync" ::: "memory");
        /* Queue before vblank, then wait until the old front buffer is free. */
        sceDisplaySetFrameBuf(present, 512, PSP_DISPLAY_PIXEL_FORMAT_8888,
                              PSP_DISPLAY_SETBUF_NEXTFRAME);
        sceDisplayWaitVblankStart();
        frame ^= 1;
        scePowerTick(PSP_POWER_TICK_ALL);
    }
    sceKernelExitGame();
    return 0;
}
