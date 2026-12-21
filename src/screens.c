#include "ui.h"
#include "version.h"
#include <ctype.h>
#include <psppower.h>
#include <psprtc.h>
#include <stdio.h>
#include <string.h>

#define SIDE_X 272
#define MID_X 376
#define FOCUS RGB(74, 49, 31)
#define ACTIVE_MOVE RGB(45, 70, 92)

static const struct {
    const char *en, *ru;
    uint32_t light, dark;
} themes[THEME_COUNT] = {{"Green", "Зелёная", RGB(238, 238, 210), RGB(118, 150, 86)},
                         {"Brown", "Коричневая", RGB(240, 217, 181), RGB(181, 136, 99)},
                         {"Blue", "Голубая", RGB(222, 227, 230), RGB(140, 162, 173)}};

static const char *side_name(int side) {
    const char *names[] = {TR("Random", "Случайный"), TR("White", "Белые"), TR("Black", "Чёрные")};
    return names[side];
}
static const char *speed(int minutes, int increment) {
    int seconds = minutes * 60 + increment * 40;
    if (seconds < 480)
        return TR("Blitz", "Блиц");
    return seconds < 1500 ? TR("Rapid", "Рапид") : TR("Classical", "Классика");
}
static void button_icon(int x, int y, Icon symbol) {
    if (ui.circle_confirm && (symbol == CROSS || symbol == CIRCLE))
        symbol = symbol == CROSS ? CIRCLE : CROSS;
    uint32_t color = symbol == CROSS      ? RGB(143, 196, 252)
                     : symbol == CIRCLE   ? RED
                     : symbol == SQUARE   ? RGB(239, 167, 209)
                     : symbol == TRIANGLE ? GREEN
                                          : MUTED;
    icon(x, y, symbol, color);
}
static int button(int x, int y, Icon symbol, const char *label) {
    button_icon(x, y, symbol);
    Font font = ui.view == HOME ? SMALL : BODY;
    int start = x + (font == SMALL ? 18 : 21);
    text(start, y + (font == SMALL ? 1 : -1), font, FG, label);
    return start + width(font, label) + (font == SMALL ? 9 : 16);
}
static void keycap(int x, int y, const char *key, const char *label) {
    int w = width(SMALL, key) + 8;
    box(x, y, w, 16, LINE);
    text(x + 4, y + 1, SMALL, FG, key);
    text(x + w + 6, y + (ui.view == HOME ? 1 : -1), ui.view == HOME ? SMALL : BODY, MUTED, label);
}
static void footer(int x) {
    rect(x, 239, 480 - x, 1, LINE);
    rect(x, 240, 480 - x, 32, BG);
}
static void heading(const char *title) {
    text(17, 7, TITLE, FG, title);
    rect(0, 37, 480, 1, LINE);
}
static void focus_row(int x, int y, int w, int h) {
    rect(x, y, w, h, FOCUS);
    rect(x, y, 3, h, ORANGE);
}
static int rate_limit(const AppState *s) {
    int delta = (int)(s->cooldown_until - ui.now);
    return s->cooldown_until && delta > 0 ? (delta + 999) / 1000 : 0;
}

static void game_clocks(const AppState *s, int y);
int menu_items(const AppState *s, MenuItem *items) {
    int n = 0;
    MenuItem local = {START_LOCAL, LOCAL, TR("Two players", "Вдвоём на PSP")};
    MenuItem games = {LIST, GAMES, TR("My games", "Мои партии")};
    MenuItem saved = {SAVED_GAMES, REWIND, TR("Saved games", "Сохранённые партии")};
    if (ui.view == PAUSE) {
        items[n++] = (MenuItem){RESUME, PLAY, TR("Resume game", "Продолжить")};
        if (ui.local) {
            items[n++] = (MenuItem){RESTART, REWIND, TR("Start over", "Начать заново")};
            items[n++] = (MenuItem){END_LOCAL, FLAG, TR("End game", "Завершить партию")};
        } else {
            items[n++] = games;
            if (s->live) {
                if (s->pos.draw_offer && s->pos.draw_offer != s->current.color)
                    items[n++] = (MenuItem){RESPOND, DRAW, TR("Reply to draw", "Ответ на ничью")};
                else if (claim_available(s, ui.now))
                    items[n++] = (MenuItem){CLAIM, FLAG, TR("Claim result", "Выбрать исход")};
                else if (s->pos.ply >= 2 && !s->pos.draw_offer && !s->pos.ai)
                    items[n++] = (MenuItem){OFFER, DRAW, TR("Offer a draw", "Предложить ничью")};
                items[n++] = s->pos.ply < 2
                                 ? (MenuItem){ABORT, FLAG, TR("Abort game", "Отменить партию")}
                                 : (MenuItem){RESIGN, FLAG, TR("Resign", "Сдаться")};
            }
        }
        items[n++] = (MenuItem){CONFIGURE, SETTINGS, TR("Settings", "Настройки")};
        items[n++] = (MenuItem){GUIDE, HELP, TR("Controls", "Управление")};
        items[n++] = (MenuItem){QUIT, EXIT, TR("Exit to XMB", "Выйти из игры")};
        return n;
    }

    MenuItem connect = {CONNECT, ONLINE, TR("Sign in to Lichess", "Войти в Lichess")};
    switch (ui.tab) {
    case TAB_SETTINGS:
        items[n++] = (MenuItem){CONFIGURE, SETTINGS, TR("Game settings", "Настройки игры")};
        items[n++] = (MenuItem){CHANGE_LANGUAGE, LANGUAGE, TR("Language", "Язык")};
        break;
    case TAB_GAME:
        if (s->connected) {
            items[n++] = (MenuItem){NEW_GAME, CLOCK, TR("Quick pairing", "Найти соперника")};
            items[n++] = (MenuItem){PLAY_AI, COMPUTER, TR("Play the computer", "С компьютером")};
            items[n++] = games;
            items[n++] = local;
            items[n++] = saved;
        } else {
            items[n++] = access_token[0] ? connect : local;
            items[n++] = access_token[0] ? local : connect;
            items[n++] = saved;
        }
        break;
    case TAB_NETWORK:
        items[n++] = s->connected ? games : connect;
        items[n++] = (MenuItem){CHECK_NETWORK, WIFI, TR("Test connection", "Проверить сеть")};
        items[n++] =
            access_token[0]
                ? (MenuItem){SIGN_OUT, EXIT, TR("Sign out", "Выйти из аккаунта")}
                : (MenuItem){FILE_LOGIN, DOCUMENT, TR("Sign in with a file", "Вход через файл")};
        break;
    case TAB_HELP:
        items[n++] = (MenuItem){GUIDE, HELP, TR("Controls", "Управление")};
        items[n++] = (MenuItem){INFO, DETAILS, TR("About Lichess PSP", "Об игре")};
        break;
    }
    return n;
}
static const char *caption(Action action) {
    switch (action) {
    case START_LOCAL:
        return TR("Offline on one PSP", "Без часов и интернета");
    case CONNECT:
        return access_token[0] ? TR("Use your saved login", "Сохранённый аккаунт")
                               : TR("Scan with your phone", "По QR-коду с телефона");
    case LIST:
        return TR("Resume a game", "Продолжить партию");
    case SAVED_GAMES:
        return TR("Replay finished games", "Повтор прошлых партий");
    case CONFIGURE:
        return TR("Board, sound and Wi-Fi", "Доска, звук и Wi-Fi");
    case CHANGE_LANGUAGE:
        return TR("English", "Русский");
    case CHECK_NETWORK:
        return TR("Wi-Fi and lichess.org", "Wi-Fi и lichess.org");
    case FILE_LOGIN:
        return TR("Use a personal token", "По личному токену");
    case SIGN_OUT:
        return TR("On this PSP only", "Только на этой PSP");
    case GUIDE:
        return TR("Buttons and shortcuts", "Кнопки и подсказки");
    case INFO:
        return TR("Version and downloads", "Версия и загрузки");
    default:
        return "";
    }
}
static void home_header(void) {
    knight(282, 7);
    text(322, 6, DISPLAY, FG, "lichess");
    ScePspDateTime time;
    if (!sceRtcGetCurrentClockLocalTime(&time)) {
        char label[16];
        if (ui.twelve_hour)
            snprintf(label, sizeof(label), "%d:%02d %s", (time.hour + 11) % 12 + 1, time.minute,
                     time.hour >= 12 ? "PM" : "AM");
        else
            snprintf(label, sizeof(label), "%02u:%02u", (unsigned)time.hour, (unsigned)time.minute);
        right(468, 8, SMALL, MUTED, label);
    }
    int battery = scePowerGetBatteryLifePercent();
    if (battery >= 0 && battery <= 100) {
        rect(446, 26, 20, 10, DIM);
        rect(447, 27, 18, 8, BG);
        rect(466, 29, 2, 4, DIM);
        for (int i = 0; i < 3 && i * 100 < battery * 3; ++i)
            rect(448 + 6 * i, 28, 4, 6, battery <= 15 ? RED : MUTED);
    }
}
static void home_menu(const AppState *s) {
    home_header();
    const char *tabs[] = {TR("Settings", "Настройки"), TR("Play", "Игра"), TR("Network", "Сеть"),
                          TR("Help", "Справка")};
    int x = 294, space = 480 - x;
    for (int i = 0; i < TAB_COUNT; ++i)
        space -= width(SMALL, tabs[i]);
    rect(SIDE_X, 49, 208, 30, PANEL);
    icon(277, 56, ARROWS, DIM);
    for (int i = 0; i < TAB_COUNT; ++i) {
        int w = width(SMALL, tabs[i]) + space / TAB_COUNT + (i < space % TAB_COUNT);
        center(x + w / 2, 56, SMALL, i == ui.tab ? ORANGE : MUTED, tabs[i]);
        if (i == ui.tab)
            rect(x, 77, w, 2, ORANGE);
        x += w;
    }

    MenuItem items[8];
    int count = menu_items(s, items);
    int compact = ui.tab == TAB_GAME && s->connected;
    int height = compact ? (count > 4 ? 26 : 32) : count == 3 ? 50 : 62;
    int top = compact ? 108 : 79 + (160 - height * count) / 2;
    if (compact) {
        icon(285, 86, WIFI, GREEN);
        fit(309, 85, 160, BODY, GREEN, s->account);
    }
    for (int i = 0; i < count; ++i) {
        MenuItem item = items[i];
        int focus = i == ui.index;
        int y = top + height / 2;
        if (focus)
            focus_row(SIDE_X, top, 208, height);
        icon(285, y - 8, item.icon, focus ? ORANGE : MUTED);
        text(310, y - (compact ? 10 : 20), ITEM, focus || !compact ? FG : MUTED, item.label);
        if (!compact)
            text(310, y + 2, BODY, MUTED, caption(item.action));
        top += height;
    }
    footer(SIDE_X);
    x = button(280, 248, CROSS, TR("OK", "ОК"));
    button(x, 248, CIRCLE, ui.tab == TAB_GAME ? TR("Exit", "Выход") : TR("Back", "Назад"));
    const char *language = TR("Русский", "English");
    keycap(472 - width(SMALL, language) - width(SMALL, "SELECT") - 14, 248, "SELECT", language);
}
static void pause_menu(const AppState *s) {
    if (!ui.local && s->pos.valid && s->pos.initial_ms > 0)
        game_clocks(s, 5);
    else
        text(285, 8, TITLE, FG, TR("Game menu", "Меню партии"));
    MenuItem items[8];
    int count = menu_items(s, items);
    int top = 42;
    for (int i = 0; i < count; ++i) {
        MenuItem item = items[i];
        int focus = i == ui.index;
        if (item.action == CONFIGURE) {
            rect(285, top + 2, 182, 1, LINE);
            top += 5;
        }
        if (focus)
            focus_row(SIDE_X, top, 208, 27);
        icon(285, top + 6, item.icon, focus ? ORANGE : MUTED);
        text(310, top + 3, ITEM, focus ? FG : MUTED, item.label);
        top += 27;
    }
    footer(SIDE_X);
    int x = button(283, 248, CROSS, TR("Enter", "Выбрать"));
    button(x, 248, CIRCLE, TR("Back", "Назад"));
}
static void qr_code(const uint8_t *qr, int cx, int cy, int max_size) {
    int size = qrcodegen_getSize(qr);
    int scale = max_size / (size + 8), edge = (size + 8) * scale;
    int left = cx - edge / 2, top = cy - edge / 2;
    rect(left, top, edge, edge, RGB(255, 255, 255));
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
            if (qrcodegen_getModule(qr, x, y))
                rect(left + (x + 4) * scale, top + (y + 4) * scale, scale, scale, RGB(0, 0, 0));
}
static void setup(void) {
    heading(TR("Sign in with a file", "Вход через файл"));
    uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(3)], temp[sizeof(code)];
    if (qrcodegen_encodeText("https://lichess.org/account/oauth/token", temp, code,
                             qrcodegen_Ecc_MEDIUM, 1, 3, qrcodegen_Mask_AUTO, true))
        qr_code(code, 92, 128, 148);
    const char *steps[] = {
        TR("Scan with your phone. Create a token with board:play access.",
           "Откройте QR-код на телефоне. Создайте токен с правом board:play."),
        TR("In PSP/GAME/LICHESS, copy config.example.ini to config.ini.",
           "В папке PSP/GAME/LICHESS скопируйте config.example.ini в config.ini."),
        TR("Paste the token after token = and restart the app. Keep this file private.",
           "Вставьте токен после token = и перезапустите игру. Не делитесь файлом.")};
    for (int i = 0; i < 3; ++i) {
        char number[3] = {(char)('1' + i), '.', 0};
        int y = 52 + i * 58;
        text(186, y, ITEM, ORANGE, number);
        wrap(207, y + 1, 257, 3, FG, steps[i]);
    }
    center(92, 209, SMALL, MUTED, "lichess.org/account/oauth/token");
    footer(0);
    int x = button(18, 248, CIRCLE, TR("Back", "Назад"));
    button(x, 248, TRIANGLE, TR("Test Wi-Fi", "Проверить Wi-Fi"));
}
static void controls(void) {
    heading(TR("Controls", "Управление"));
    const char *keys[] = {TR("D-pad", "Крестовина"), "START", "SELECT", "L / R"};
    const char *actions[] = {
        TR("Move the cursor, switch tabs or change an option",
           "Двигать курсор, менять вкладку или настройку"),
        TR("Choose a piece, then a square", "Выбрать фигуру, затем поле для хода"),
        TR("Deselect, cancel or go back", "Снять выделение или вернуться назад"),
        TR("Show current online games", "Открыть текущие партии на Lichess"),
        TR("Reply to a draw offer or claim a result",
           "Ответить на предложение ничьей или выбрать исход"),
        TR("Open the game menu", "Открыть меню партии"),
        TR("Flip the board during a game", "Повернуть доску во время игры"),
        TR("Cycle pieces or legal moves. After a game, review moves",
           "Сменить фигуру или поле. После партии листать ходы")};
    for (int i = 0; i < 8; ++i) {
        int y = 43 + i * 20;
        if (i > 0 && i < 5)
            button_icon(47, y, CROSS + i - 1);
        else
            center(56, y, BODY, FG, keys[i ? i - 4 : 0]);
        text(111, y, BODY, MUTED, actions[i]);
    }
    rect(16, 209, 448, 1, LINE);
    text(17, 215, BODY, FG,
         TR("To castle, move your king two squares toward the rook.",
            "Для рокировки передвиньте короля на два поля к ладье."));
    footer(0);
    button(17, 248, CIRCLE, TR("Back", "Назад"));
}

static void choice(int x, int y, int w, int h, int picked, int focus) {
    rect(x, y, w, h, picked ? (focus ? FOCUS : ACTIVE_MOVE) : PANEL);
    if (picked)
        rect(x, y + h - 3, w, 3, focus ? ORANGE : BLUE);
}
static void options(void) {
    const GameOptions *o = &ui.options;
    int ai = o->opponent == OPPONENT_AI;
    heading(ai ? TR("Play the computer", "Игра с компьютером")
               : TR("Quick pairing", "Поиск соперника"));
    const ClockPreset *clock = &clock_presets[o->clock];
    char info[96];
    if (clock->increment)
        snprintf(info, sizeof(info), TR("%d min + %d sec per move", "%d мин + %d сек за ход"),
                 clock->minutes, clock->increment);
    else
        snprintf(info, sizeof(info), TR("%d minutes, no increment", "%d минут без добавления"),
                 clock->minutes);
    right(462, 13, BODY, MUTED, info);
    for (int i = 0; i < CLOCK_PRESET_COUNT; ++i) {
        const ClockPreset *preset = &clock_presets[i];
        int x = 16 + 114 * i;
        choice(x, 47, 106, 65, o->clock == i, ui.index == CLOCK_TYPE);
        snprintf(info, sizeof(info), "%d + %d", preset->minutes, preset->increment);
        center(x + 53, 53, TITLE, o->clock == i ? FG : MUTED, info);
        center(x + 53, 81, BODY, o->clock == i ? FG : DIM,
               speed(preset->minutes, preset->increment));
    }
    text(17, 133, ITEM, ui.index == STRENGTH ? ORANGE : MUTED,
         ai ? TR("Level", "Уровень") : TR("Mode", "Режим"));
    for (int i = 0; i < (ai ? 8 : 2); ++i) {
        int step = ai ? 45 : 180;
        int x = 109 + step * i;
        int selected = ai ? o->level == i + 1 : o->rated == i;
        char level[] = {(char)('1' + i), 0};
        const char *label = ai  ? level
                            : i ? TR("Rated", "Рейтинговая")
                                : TR("Casual", "Без рейтинга");
        choice(x, 123, step - 5, 40, selected, ui.index == STRENGTH);
        center(x + (step - 5) / 2, 132, ITEM, selected ? FG : MUTED, label);
    }
    text(17, 188, ITEM, ui.index == SIDE ? ORANGE : MUTED, TR("Color", "Цвет"));
    for (int i = 0; i < 3; ++i) {
        int x = 109 + i * 120;
        choice(x, 175, 115, 44, o->color == i, ui.index == SIDE);
        int left = x + (115 - width(ITEM, side_name(i)) - 22) / 2;
        if (!i)
            icon(left, 188, SHUFFLE, MUTED);
        else
            small_piece(left, 188, i == 1 ? 'K' : 'k');
        text(left + 22, 186, ITEM, o->color == i ? FG : MUTED, side_name(i));
    }
    footer(0);
    int x = button(17, 248, ARROWS, TR("Change", "Изменить"));
    x = button(x, 248, CROSS, TR("Continue", "Далее"));
    button(x, 248, CIRCLE, TR("Back", "Назад"));
}
static void settings(const AppState *s) {
    const char *items[] = {TR("Board", "Доска"), TR("Show legal moves", "Возможные ходы"),
                           TR("Auto-flip (local)", "Автоповорот вдвоём"), TR("Sound", "Звук"),
                           TR("Wi-Fi profile", "Профиль Wi-Fi")};
    int playing = s->pos.valid && !s->pos.ended;
    text(284, 10, TITLE, FG, TR("Settings", "Настройки"));
    rect(282, 41, 188, 1, LINE);
    for (int i = 0; i < (playing ? PROFILE : PROFILE + 1); ++i) {
        int y = 50 + 33 * i, focus = i == ui.index;
        if (focus)
            focus_row(SIDE_X, y, 208, 32);
        text(282, y + 7, BODY, focus ? FG : MUTED, items[i]);
        if (i == THEME) {
            right(469, y + 7, BODY, focus ? ORANGE : FG,
                  TR(themes[ui.theme].en, themes[ui.theme].ru));
        } else if (i == PROFILE) {
            char profile[12];
            snprintf(profile, sizeof(profile), "%d", wifi_profile);
            right(469, y + 7, BODY, focus ? ORANGE : FG, profile);
        } else {
            int on = i == TARGETS ? ui.show_targets : i == AUTO_FLIP ? ui.auto_flip : ui.sound;
            box(439, y + 9, 30, 14, on ? RGB(93, 141, 38) : LINE);
            box(on ? 456 : 441, y + 11, 11, 10, FG);
        }
    }
    if (playing && !ui.local && s->pos.initial_ms > 0)
        game_clocks(s, 191);
    footer(SIDE_X);
    int x = button(282, 248, ARROWS, TR("Change", "Изменить"));
    button(x, 248, CIRCLE, TR("Back", "Назад"));
}
static void about(void) {
    heading(TR("About Lichess PSP", "Об игре"));
    uint8_t temp[qrcodegen_BUFFER_LEN_FOR_VERSION(3)], code[sizeof(temp)];
    if (qrcodegen_encodeText("https://github.com/Vaneshik/lichess-psp", temp, code,
                             qrcodegen_Ecc_MEDIUM, 1, 3, qrcodegen_Mask_AUTO, true))
        qr_code(code, 101, 138, 148);
    text(199, 61, TITLE, FG, "Lichess PSP  " APP_VERSION);
    wrap(200, 100, 258, 3, MUTED,
         TR("An unofficial chess client for PSP. Play on one console or online at lichess.org.",
            "Неофициальный клиент Lichess для PSP. Играйте вдвоём или по сети на lichess.org."));
    wrap(200, 169, 252, 3, FG,
         TR("Scan for downloads, instructions and source code.",
            "По QR-коду доступны сборки, инструкции и исходный код."));
    footer(0);
    button(17, 248, CIRCLE, TR("Back", "Назад"));
}

static void confirmation(const AppState *s) {
    int active = !ui.local && s->pos.valid && !s->pos.ended;
    shade(0, 0, 480, 272, BG, 104);
    if (active && s->pos.initial_ms > 0)
        game_clocks(s, 8);

    char title_buf[128], details[160];
    const char *title, *description;
    int alternative = ui.confirm == RESPOND || ui.confirm == CLAIM;
    int rated = 0;
    switch (ui.confirm) {
    case NEW_GAME: {
        const GameOptions *o = &ui.options;
        int ai = o->opponent == OPPONENT_AI;
        rated = !ai && o->rated;
        const ClockPreset *clock = &clock_presets[o->clock];
        if (ai)
            snprintf(title_buf, sizeof(title_buf),
                     TR("Play the computer at level %d?", "Сыграть с компьютером на уровне %d?"),
                     o->level);
        else
            strcpy(title_buf, TR("Find an opponent?", "Начать поиск соперника?"));
        title = title_buf;
        snprintf(details, sizeof(details), "%s  %s   •   %s   •   %s", clock->label,
                 speed(clock->minutes, clock->increment),
                 rated ? TR("Rated", "Рейтинговая") : TR("Casual", "Без рейтинга"),
                 side_name(o->color));
        description = details;
        break;
    }
    case SIGN_OUT:
        title = TR("Sign out of Lichess?", "Выйти из аккаунта Lichess?");
        description = s->saved_login ? TR("This removes your saved login from the PSP.",
                                          "Сохранённый вход на этой PSP будет удалён.")
                                     : TR("Your config.ini will stay unchanged.",
                                          "Файл config.ini останется без изменений.");
        break;
    case OFFER:
        title = TR("Offer a draw?", "Предложить ничью?");
        description = TR("If accepted, the game ends in a draw.",
                         "Если соперник согласится, партия закончится вничью.");
        break;
    case RESPOND:
        title = TR("Your opponent offers a draw.", "Соперник предлагает ничью.");
        description = TR("Accept to end the game or decline to keep playing.",
                         "Примите ничью или отклоните её и продолжайте игру.");
        break;
    case CLAIM:
        title = TR("Your opponent has left.", "Соперник вышел из игры.");
        description = TR("You can claim a win or a draw, or keep waiting.",
                         "Можно заявить победу или ничью либо дождаться соперника.");
        break;
    case ABORT:
        title = TR("Abort this game?", "Отменить партию?");
        description =
            TR("The game will end without a result.", "Партия завершится без результата.");
        break;
    case RESIGN:
        title = TR("Resign this game?", "Сдаться?");
        description = TR("Your opponent will win.", "Победа достанется сопернику.");
        break;
    case END_LOCAL:
        title = TR("Return to the main menu?", "Вернуться в главное меню?");
        description = TR("The current game will be lost.", "Текущая партия не сохранится.");
        break;
    case DELETE_SAVED:
        title = TR("Delete this saved game?", "Удалить сохранённую партию?");
        description = TR("It will be removed from the memory stick.",
                         "Файл партии будет удалён с карты памяти.");
        break;
    case RESTART:
        title = TR("Start a new game?", "Начать новую партию?");
        description = TR("The current game will be lost.", "Текущая партия не сохранится.");
        break;
    default:
        title = TR("Exit Lichess PSP?", "Выйти из Lichess PSP?");
        description = ui.local ? TR("Your local game will be lost.", "Партия не сохранится.")
                      : active ? TR("Your game and clock will continue on Lichess.",
                                    "Партия на Lichess продолжится. Часы не остановятся.")
                               : TR("Return to the PSP home menu.", "Вернуться в меню PSP.");
        break;
    }
    shade(0, 49, 480, 161, PANEL, 243);
    rect(0, 49, 480, 1, DIM);
    rect(0, 209, 480, 1, DIM);
    center(240, 67, TITLE, FG, title);
    center(240, 105, ITEM, MUTED, description);
    if (rated)
        center(240, 132, BODY, ORANGE,
               TR("This game will affect your rating.", "Эта партия повлияет на ваш рейтинг."));
    if (alternative) {
        button(114, 161, CROSS,
               ui.confirm == RESPOND ? TR("Accept", "Принять") : TR("Claim win", "Победа"));
        button(264, 161, SQUARE,
               ui.confirm == RESPOND ? TR("Decline", "Отклонить") : TR("Claim draw", "Ничья"));
    } else {
        int y = rated ? 160 : 147;
        for (int i = 0; i < 2; ++i) {
            if (i == ui.index)
                box(137 + i * 112, y, 94, 30, ACTIVE_MOVE);
            center(184 + i * 112, y + 5, ITEM, i == ui.index ? FG : MUTED,
                   i == 0 ? TR("Yes", "Да") : TR("No", "Нет"));
        }
    }
    footer(0);
    if (alternative)
        button(17, 248, CIRCLE, TR("Later", "Позже"));
    else {
        int x = button(17, 248, ARROWS, TR("Select", "Выбрать"));
        x = button(x, 248, CROSS, TR("Enter", "Принять"));
        button(x, 248, CIRCLE, TR("Back", "Назад"));
    }
}
static void phone_sign_in(const LoginPrompt *login) {
    qr_code(login->qr, 121, 119, 225);
    text(249, 12, TITLE, FG, TR("Sign in to Lichess", "Вход в Lichess"));
    wrap(250, 50, 215, 3, FG,
         TR("Connect your phone to the same Wi-Fi as this PSP.",
            "Подключите телефон к той же сети Wi-Fi, что и PSP."));
    wrap(250, 107, 215, 3, FG,
         TR("Scan the code and approve access on lichess.org.",
            "Наведите камеру на код и разрешите доступ на lichess.org."));
    text(250, 164, SMALL, MUTED, TR("Check the PSP address", "Сверьте адрес PSP на сайте"));
    text(250, 181, ITEM, BLUE, login->address);
    int delta = (int)(login->until - ui.now);
    int seconds = delta > 0 ? (delta + 999) / 1000 : 0;
    char time[64];
    snprintf(time, sizeof(time), TR("Code expires in %d:%02d", "Код действует ещё %d:%02d"),
             seconds / 60, seconds % 60);
    text(250, 211, BODY, MUTED, time);
    footer(0);
    int x = button(17, 248, CIRCLE, TR("Cancel", "Отмена"));
    button(x, 248, SQUARE, TR("Sign in with a file", "Вход через файл"));
}
static void login_confirmation(const LoginPrompt *login) {
    heading(TR("Is this your account?", "Это ваш аккаунт?"));
    center(240, 56, TITLE, FG, login->username);
    center(240, 101, BODY, MUTED,
           TR("The saved token is stored as plain text on your memory card.",
              "Токен сохранится на карте памяти в открытом виде."));
    center(240, 124, BODY, MUTED,
           TR("On a shared PSP, sign in for this session only.",
              "Если PSP общая, войдите только на этот раз."));
    button(109, 171, CROSS, TR("Sign in and remember", "Войти и запомнить"));
    button(109, 205, SQUARE, TR("This session only", "Только сейчас"));
    footer(0);
    button(17, 248, CIRCLE, TR("Cancel", "Отмена"));
}
static void network_status(const AppState *s) {
    char buf[128];
    if (s->login.address[0]) {
        phone_sign_in(&s->login);
        return;
    }
    if (s->login.username[0]) {
        login_confirmation(&s->login);
        return;
    }
    if (ui.view == NOTICE) {
        const char *title = "Lichess";
        if (rate_limit(s))
            title = TR("Please wait", "Подождите немного");
        else if (ui.request == CMD_DIAGNOSTIC)
            title = TR("Connection test", "Проверка сети");
        else if (ui.request == CMD_LIST || (ui.request == CMD_CONNECT && s->connected))
            title = TR("My games", "Мои партии");
        else if (ui.request == CMD_CONNECT)
            title = TR("Sign in", "Вход в Lichess");
        heading(title);
        wrap(26, 73, 428, 6, FG, ui.hint);
        if (rate_limit(s)) {
            snprintf(buf, sizeof(buf), TR("Try again in %d s", "Можно повторить через %d с"),
                     rate_limit(s));
            text(26, 191, ITEM, ORANGE, buf);
        }
        footer(0);
        int x = 17;
        if (ui.request == CMD_CONNECT && !s->connected) {
            if (!rate_limit(s))
                x = button(x, 248, CROSS, TR("Try again", "Повторить"));
            x = button(x, 248, SQUARE, TR("Sign in with a file", "Вход через файл"));
        }
        button(x, 248, CIRCLE, TR("Back", "Назад"));
        return;
    }
    int search = ui.view == SEARCH;
    const char *title = TR("Opening game", "Открываем партию");
    if (search)
        title = TR("Quick pairing", "Быстрая игра");
    else if (ui.view == WAITING) {
        switch (ui.request) {
        case CMD_CONNECT:
            title = TR("Signing in", "Вход в Lichess");
            break;
        case CMD_SIGN_OUT:
            title = TR("Signing out", "Выход из аккаунта");
            break;
        case CMD_LIST:
            title = TR("Loading games", "Загрузка партий");
            break;
        case CMD_DIAGNOSTIC:
            title = TR("Testing Wi-Fi", "Проверка Wi-Fi");
            break;
        case CMD_NEW_GAME:
            title = TR("Starting game", "Новая партия");
            break;
        case CMD_CANCEL_SEARCH:
            title = TR("Cancelling search", "Отмена поиска");
            break;
        }
    }
    unsigned int elapsed = (ui.now - ui.started) / 1000;
    snprintf(buf, sizeof(buf), "%02u:%02u", elapsed / 60, elapsed % 60);
    knight(222, 11);
    center(240, 58, TITLE, FG, title);
    center(240, 89, DISPLAY, FG, buf);
    rect(132, 131, 216, 3, LINE);
    int offset = (ui.now / 6) % 320;
    rect(132 + (offset <= 160 ? offset : 320 - offset), 131, 56, 3, BLUE);
    if (search) {
        snprintf(buf, sizeof(buf), "%s   •   %s   •   %s", clock_presets[ui.options.clock].label,
                 ui.options.rated ? TR("Rated", "Рейтинговая") : TR("Casual", "Без рейтинга"),
                 side_name(ui.options.color));
        center(240, 147, ITEM, FG, buf);
    } else if (s->request_active) {
        center(240, 147, BODY, MUTED, s->request_phase);
    }
    if (width(BODY, s->message) <= 436)
        center(240, 185, BODY, MUTED, s->message);
    else
        fit(22, 185, 436, BODY, MUTED, s->message);
    footer(0);
    if (search || s->request_cancelable)
        button(17, 248, CIRCLE,
               search ? TR("Cancel search", "Отменить поиск") : TR("Cancel", "Отмена"));
    else if (ui.view == BOARD)
        button(17, 248, SQUARE, TR("My games", "Мои партии"));
}

static int square_of(const char *move) {
    return (move[1] - '1') * 8 + move[0] - 'a';
}
static int board_x(int sq, int flip) {
    return (flip ? 7 - sq % 8 : sq % 8) * 34;
}
static int board_y(int sq, int flip) {
    return (flip ? sq / 8 : 7 - sq / 8) * 34;
}
static uint32_t mix(uint32_t a, uint32_t b, int percent) {
    int r = ((a & 255) * (100 - percent) + (b & 255) * percent) / 100;
    int g = (((a >> 8) & 255) * (100 - percent) + ((b >> 8) & 255) * percent) / 100;
    int blue = (((a >> 16) & 255) * (100 - percent) + ((b >> 16) & 255) * percent) / 100;
    return RGB(r, g, blue);
}
static void markers(int x, int y, int occupied) {
    int edge = occupied ? 17 : 5;
    for (int dy = -edge; dy < edge; ++dy)
        for (int dx = -edge; dx < edge; ++dx) {
            int d2 = (2 * dx + 1) * (2 * dx + 1) + (2 * dy + 1) * (2 * dy + 1);
            if (occupied && d2 > 1170)
                blend(x + 17 + dx, y + 17 + dy, RGB(20, 85, 30), d2 > 1280 ? 110 : d2 - 1170);
            else if (!occupied && d2 < 98)
                blend(x + 17 + dx, y + 17 + dy, RGB(20, 85, 30), d2 < 62 ? 144 : (98 - d2) * 4);
        }
}
static void moving_piece(const Position *p, int from, int to, int t, int flip) {
    int x = board_x(to, flip), y = board_y(to, flip);
    piece(x + (board_x(from, flip) - x) * t / 15625, y + (board_y(from, flip) - y) * t / 15625,
          p->board[to]);
}
static void board(const Position *p, int flip) {
    int last_from = p->last[0] ? square_of(p->last) : -1;
    int last_to = p->last[0] ? square_of(p->last + 2) : -1;
    unsigned int elapsed = ui.now - ui.moved_at;
    int moving = ui.view == BOARD && last_to >= 0 && ui.moved_at && elapsed < 125;
    int rook = -1;
    if (moving && (p->board[last_to] == 'K' || p->board[last_to] == 'k') &&
        (last_to == last_from + 2 || last_to == last_from - 2))
        rook = (last_from + last_to) / 2;
    uint32_t light = themes[ui.theme].light, dark = themes[ui.theme].dark;
    char checked = position_check(p, p->turn) ? (p->turn == 'w' ? 'K' : 'k') : 0;
    for (int sq = 0; sq < 64; ++sq) {
        int x = board_x(sq, flip), y = board_y(sq, flip), pale = (sq / 8 + sq % 8) % 2;
        uint32_t tile = pale ? light : dark;
        if (sq == last_from || sq == last_to)
            tile = mix(tile, ui.theme == 0 ? RGB(0, 155, 199) : RGB(155, 199, 0), 41);
        if (sq == ui.selected)
            tile = mix(tile, RGB(20, 85, 30), 50);
        rect(x, y, 34, 34, tile);
        if (p->board[sq] == checked) {
            for (int dy = -17; dy < 17; ++dy)
                for (int dx = -17; dx < 17; ++dx) {
                    int d2 = dx * dx + dy * dy;
                    if (d2 < 289)
                        blend(x + 17 + dx, y + 17 + dy, RGB(240, 28, 12), 245 - d2 * 245 / 289);
                }
        }
        if (p->board[sq] != '.' && !(moving && (sq == last_to || sq == rook)))
            piece(x, y, p->board[sq]);
        if (ui.show_targets && (ui.targets & (UINT64_C(1) << sq)))
            markers(x, y, p->board[sq] != '.');
        if (ui.view != HOME && ui.view != CONFIRM && (x == 238 || y == 238)) {
            uint32_t ink = pale ? mix(dark, BG, 25) : light;
            if (x == 238) {
                char rank[] = {(char)('1' + sq / 8), 0};
                text(x + 28, y - 1, COORD, ink, rank);
            }
            if (y == 238) {
                char file[] = {(char)('a' + sq % 8), 0};
                text(x + 1, y + 24, COORD, ink, file);
            }
        }
        if ((ui.view == BOARD || ui.view == PROMOTE) && !p->ended && sq == ui.cursor) {
            outline(x, y, 34, 34, RGB(28, 54, 72));
            outline(x + 1, y + 1, 32, 32, RGB(255, 255, 255));
        }
    }
    if (moving) {
        int t = (125 - (int)elapsed) * (125 - (int)elapsed);
        if (rook >= 0)
            moving_piece(p, last_from + (last_to > last_from ? 3 : -4), rook, t, flip);
        moving_piece(p, last_from, last_to, t, flip);
    }
}
static void board_preview(void) {
    Position initial = {0};
    position_fen(&initial, "startpos");
    board(&initial, 0);
}

static void current_games(const AppState *s) {
    if (!s->game_count) {
        heading(TR("My games", "Мои партии"));
        knight(222, 71);
        center(240, 117, TITLE, FG, TR("No games in progress", "Нет текущих партий"));
        int active = s->pos.valid && !s->pos.ended;
        center(240, 155, BODY, MUTED,
               active ? TR("Return to the board to check the result.",
                           "Вернитесь к доске, чтобы проверить результат.")
                      : TR("Start a game or refresh the list.",
                           "Начните партию или обновите список."));
        footer(0);
        int x = button(18, 248, CROSS,
                       active ? TR("Board", "К доске") : TR("New game", "Новая партия"));
        x = button(x, 248, SQUARE, TR("Refresh", "Обновить"));
        button(x, 248, CIRCLE, TR("Back", "Назад"));
        return;
    }
    const Game *chosen = &s->games[ui.index];
    Position preview = {0};
    if (s->pos.valid && !strcmp(chosen->id, s->current.id))
        board(&s->pos, chosen->color == 'b');
    else if (position_fen(&preview, chosen->fen)) {
        if (strlen(chosen->last) >= 4)
            strcpy(preview.last, chosen->last);
        board(&preview, chosen->color == 'b');
    } else {
        knight(118, 100);
        center(136, 155, BODY, MUTED, TR("Preview unavailable", "Позиция недоступна"));
    }
    text(284, 9, TITLE, FG, TR("My games", "Мои партии"));
    char buf[32];
    if (s->game_count > 1) {
        snprintf(buf, sizeof(buf), "%d / %d", ui.index + 1, s->game_count);
        right(468, 14, BODY, MUTED, buf);
    }
    int first = ui.index > 3 ? ui.index - 3 : 0;
    for (int i = first; i < s->game_count && i < first + 4; ++i) {
        const Game *g = &s->games[i];
        int focus = i == ui.index, y = 44 + 48 * (i - first);
        if (focus)
            focus_row(SIDE_X, y, 208, 47);
        small_piece(282, y + 7, g->color == 'w' ? 'K' : 'k');
        fit(304, y + 4, 165, ITEM, FG, g->opponent);
        text(304, y + 25, BODY, g->my_turn ? GREEN : MUTED,
             g->my_turn ? TR("Your turn", "Ваш ход") : TR("Their turn", "Ход соперника"));
        if (g->seconds_left >= 0) {
            snprintf(buf, sizeof(buf), "%d:%02d", g->seconds_left / 60, g->seconds_left % 60);
            right(469, y + 25, BODY, FG, buf);
        }
    }
    footer(SIDE_X);
    button(281, 248, CROSS, TR("Play", "Играть"));
    button(359, 248, CIRCLE, TR("Back", "Назад"));
    if (s->game_count < 4)
        button(285, 209, SQUARE, TR("Refresh list", "Обновить список"));
    else
        button_icon(454, 248, SQUARE);
}
static int clock_label(char *buf, const AppState *s, char side) {
    const Position *p = &s->pos;
    int ms = side == 'w' ? p->wtime : p->btime;
    int ticking = side == p->turn && p->expiration_ms <= 0 && p->ply >= 2 && s->live && !p->ended;
    unsigned int age = ticking ? ui.now - s->clock_at : 0;
    unsigned int left = ms > 0 && (unsigned int)ms > age ? (unsigned int)ms - age : 0;
    if (ms < 0)
        strcpy(buf, "--:--");
    else if (left < 10000)
        snprintf(buf, 24, "0:%02u.%u", left / 1000, (left % 1000) / 100);
    else {
        unsigned int seconds = (left + 999) / 1000;
        snprintf(buf, 24, "%02u:%02u", seconds / 60, seconds % 60);
    }
    return ms < 0 ? -1 : (int)left;
}
static void game_clocks(const AppState *s, int y) {
    for (int i = 0; i < 2; ++i) {
        int x = SIDE_X + i * 105;
        char label[24], side = i ? 'b' : 'w';
        int ms = clock_label(label, s, side);
        int active = side == s->pos.turn;
        int low = ms >= 0 && ms < 30000;
        rect(x, y, 103, 29, active ? (low ? RGB(117, 45, 38) : RGB(56, 83, 37)) : TILE);
        small_piece(x + 8, y + 7, i ? 'k' : 'K');
        right(x + 94, y + 5, ITEM, low && !active ? RED : FG, label);
    }
}
static void material(const Position *p, char side, int x, int y, int end) {
    const char *kinds = "PNBRQ";
    const int value[] = {1, 3, 3, 5, 9};
    int delta[5] = {0}, points = 0;
    for (int square = 0; square < 64; ++square) {
        unsigned char c = p->board[square];
        if (c == '.')
            continue;
        const char *match = strchr(kinds, toupper(c));
        if (match)
            delta[match - kinds] += (isupper(c) ? 'w' : 'b') == side ? 1 : -1;
    }
    for (int i = 0; i < 5; ++i)
        points += value[i] * delta[i];
    if (points > 0) {
        char label[12];
        snprintf(label, sizeof(label), "+%d", points);
        right(end, y + 1, SMALL, MUTED, label);
        end -= width(SMALL, label) + 3;
    }
    for (int i = 0; i < 5; ++i) {
        for (int k = 0; k < delta[i] && x + 16 <= end; ++k) {
            small_piece(x, y, side == 'w' ? tolower(kinds[i]) : kinds[i]);
            x += k + 1 < delta[i] ? 7 : 14;
        }
    }
}
static void player(const AppState *s, char side, int top) {
    const Position *p = &s->pos;
    int white = side == 'w', active = side == p->turn;
    const char *name = ui.local ? side_name(white ? 1 : 2) : white ? p->white : p->black;
    int y = ui.local ? (top ? 11 : 207) : (top ? 4 : 215);
    small_piece(281, y + 2, white ? 'K' : 'k');
    if (ui.local) {
        text(303, y, ITEM, active ? FG : MUTED, name);
        material(p, side, 364, y + 2, 469);
        return;
    }
    int rating = white ? p->white_rating : p->black_rating;
    char label[24];
    if (rating) {
        snprintf(label, sizeof(label), "%d", rating);
        right(469, y + 1, BODY, MUTED, label);
    }
    fit(302, y, rating ? 130 : 166, ITEM, active ? FG : MUTED, name);
    int line = top ? 28 : 177;
    int ms = clock_label(label, s, side);
    int low = ms >= 0 && ms < 30000;
    int left = width(DISPLAY, label) > 91 ? 358 : 370;
    rect(left, line, 480 - left, 35, active ? (low ? RGB(117, 45, 38) : RGB(56, 83, 37)) : TILE);
    if (p->initial_ms > 0 && ms > 0) {
        int bar =
            ms >= p->initial_ms ? 480 - left : (int)((int64_t)ms * (480 - left) / p->initial_ms);
        rect(left, top ? line + 33 : line, bar, 2, low ? RED : RGB(99, 145, 48));
    }
    center((left + 480) / 2, line, DISPLAY, active ? FG : MUTED, label);
    material(p, side, 282, line + 10, left - 6);
}

/* One notation table for the game and review. A starting FEN can give Black
 * the first move and can start later than move one. */
static void move_table(const Position *p, int ply, int y, int rows) {
    if (!p->ply || p->ply > REVIEW_PLIES)
        return;
    int start = (p->fullmove - 1) * 2 + (p->turn == 'b') - p->ply;
    int current = (start + ply - 1) / 2;
    int last = (start + p->ply - 1) / 2;
    int first = current - rows / 2;
    if (first > last - rows + 1)
        first = last - rows + 1;
    if (first < start / 2)
        first = start / 2;
    int offset = 2 * first - start;
    int begin = offset < 0 ? 0 : offset;
    int stop = offset + 2 * rows;
    if (stop > p->ply)
        stop = p->ply;
    MoveText moves[16];
    if (!position_notation(p, begin, stop - begin, moves))
        return;
    for (int row = 0; row < rows && first + row <= last; ++row) {
        int line = y + row * 20;
        char number[16];
        snprintf(number, sizeof(number), "%d", first + row + 1);
        rect(SIDE_X, line, 36, 20, TILE);
        right(298, line + 2, BODY, DIM, number);
        for (int side = 0; side < 2; ++side) {
            int i = offset + row * 2 + side, x = 308 + side * 86;
            if (i < begin || i >= stop)
                continue;
            if (i + 1 == ply)
                rect(x, line, 86, 20, ACTIVE_MOVE);
            text(x + 10, line, ITEM, i + 1 == ply ? FG : MUTED, moves[i - begin]);
        }
    }
}

static const char *reason(const char *status) {
    if (!strcmp(status, "mate"))
        return TR("Checkmate", "Мат");
    if (!strcmp(status, "resign"))
        return TR("Resignation", "Игрок сдался");
    if (!strcmp(status, "stalemate"))
        return TR("Stalemate", "Пат");
    if (!strcmp(status, "timeout"))
        return TR("A player left the game", "Игрок покинул партию");
    if (!strcmp(status, "outoftime"))
        return TR("Time ran out", "Время истекло");
    if (!strcmp(status, "aborted"))
        return TR("Game cancelled", "Партия отменена");
    if (!strcmp(status, "noStart"))
        return TR("No first move", "Нет первого хода");
    if (!strcmp(status, "repetition"))
        return TR("Threefold repetition", "Троекратное повторение");
    if (!strcmp(status, "fiftyMoves"))
        return TR("50-move rule", "Правило 50 ходов");
    if (!strncmp(status, "insufficientMaterial", 20))
        return TR("Insufficient material", "Недостаточно материала");
    if (!strcmp(status, "cheat"))
        return TR("Fair play ruling", "Решение Lichess");
    return "";
}
static void result(const AppState *s) {
    const Position *p = &s->pos;
    int no_score = !p->winner && (!strcmp(p->reason, "aborted") || !strcmp(p->reason, "noStart") ||
                                  !strcmp(p->reason, "unknownFinish"));
    const char *title = no_score     ? TR("Game over", "Игра окончена")
                        : !p->winner ? TR("Draw", "Ничья")
                        : ui.local   ? (p->winner == 'w' ? TR("White wins", "Белые победили")
                                                         : TR("Black wins", "Чёрные победили"))
                        : p->winner == s->current.color ? TR("You won", "Вы победили")
                                                        : TR("You lost", "Вы проиграли");
    center(MID_X, 18, TITLE, FG, title);
    center(MID_X, 48, BODY, MUTED, reason(p->reason));
    if (!no_score) {
        for (int i = 0; i < 2; ++i) {
            char side = i ? 'b' : 'w';
            int y = 89 + 27 * i;
            const char *name = ui.local ? side_name(i + 1) : i ? p->black : p->white;
            small_piece(281, y + 1, i ? 'k' : 'K');
            fit(302, y, 137, ITEM, FG, name);
            right(467, y, ITEM, p->winner == side ? GREEN : MUTED,
                  !p->winner          ? "½"
                  : p->winner == side ? "1"
                                      : "0");
        }
    }
    rect(284, 154, 184, 1, LINE);
    if (p->ply && p->ply <= REVIEW_PLIES)
        keycap(285, 172, "L / R", TR("Review moves", "Смотреть ходы"));
    button(285, 206, CROSS,
           ui.local ? TR("Play again", "Сыграть ещё") : TR("New game", "Новая партия"));
    footer(SIDE_X);
    button(285, 248, CIRCLE, TR("Main menu", "В меню"));
}
static void review(const Position *game) {
    Position frame = {0};
    if (!position_review(game, ui.index, &frame))
        return;
    board(&frame, ui.flipped);
    char progress[30];
    snprintf(progress, sizeof(progress), "%d / %d", ui.index, game->ply);
    if (ui.replay) {
        char names[72];
        snprintf(names, sizeof(names), "%s - %s", game->white, game->black);
        fit(284, 10, 130, BODY, FG, names);
    } else
        text(284, 9, ITEM, FG, TR("Game review", "Просмотр"));
    right(468, 11, BODY, MUTED, progress);
    rect(272, 35, 208, 143, PANEL);
    move_table(game, ui.index, 36, 7);
    keycap(283, 185, "L / R", TR("Step", "Ход"));
    button(355, 185, UP_DOWN, TR("First / last", "Начало / конец"));
    int x = button(283, 210, CROSS, ui.autoplay ? TR("Pause", "Пауза") : TR("Play", "Авто"));
    if (!ui.replay)
        button(x + 6, 210, SQUARE, ui.review_saved ? TR("Saved", "Сохранено") : TR("Save", "Сохранить"));
    footer(SIDE_X);
    button(283, 248, CIRCLE, ui.replay ? TR("Back", "Назад") : TR("Result", "Итог"));
    keycap(372, 248, "SELECT", TR("Flip", "Поворот"));
}
static void saved_games_screen(void) {
    if (!saved_count) {
        heading(TR("Saved games", "Сохранённые партии"));
        knight(222, 71);
        center(240, 117, TITLE, FG, TR("No saved games yet", "Сохранённых партий пока нет"));
        center(240, 155, BODY, MUTED,
               TR("After a game, press L or R to review it, then press Square to save.",
                  "После партии нажмите L или R для просмотра, затем Квадрат."));
        footer(0);
        button(18, 248, CIRCLE, TR("Back", "Назад"));
        return;
    }
    if (replay_loaded == ui.index)
        board(&replay_game, 0);
    else {
        knight(118, 100);
        center(136, 155, BODY, MUTED, TR("Cannot read this game", "Не удалось прочитать"));
    }
    char buf[40];
    /* Only the newest SAVED_MAX games are opened; say when there are more. */
    if (saved_total > saved_count)
        snprintf(buf, sizeof(buf), TR("%d / %d of %d", "%d / %d из %d"), ui.index + 1,
                 saved_count, saved_total);
    else
        snprintf(buf, sizeof(buf), "%d / %d", ui.index + 1, saved_count);
    right(468, 14, BODY, MUTED, buf);
    fit(284, 9, 468 - 8 - width(BODY, buf) - 284, TITLE, FG, TR("Saved games", "Сохранённые"));
    int first = ui.index > 3 ? ui.index - 3 : 0;
    for (int i = first; i < saved_count && i < first + 4; ++i) {
        const SavedInfo *g = &saved_games[i];
        int focus = i == ui.index, y = 44 + 48 * (i - first);
        if (focus)
            focus_row(SIDE_X, y, 208, 47);
        char names[72];
        snprintf(names, sizeof(names), "%s - %s", g->white, g->black);
        fit(282, y + 4, 187, ITEM, focus ? FG : MUTED, names);
        snprintf(buf, sizeof(buf), "%s   %d %s", g->date, (g->plies + 1) / 2,
                 TR("moves", "ход."));
        text(282, y + 25, BODY, MUTED, buf);
        right(469, y + 25, BODY, FG, !strcmp(g->result, "1/2-1/2") ? "½-½" : g->result);
    }
    footer(SIDE_X);
    int x = button(281, 248, CROSS, TR("Watch", "Смотреть"));
    x = button(x, 248, TRIANGLE, TR("Delete", "Удалить"));
    button(x, 248, CIRCLE, TR("Back", "Назад"));
}

static void game(const AppState *s) {
    const Position *p = &s->pos;
    if (p->ended) {
        result(s);
        return;
    }
    player(s, ui.flipped ? 'w' : 'b', 1);
    player(s, ui.flipped ? 'b' : 'w', 0);
    int top = ui.local ? 44 : 65, bottom = ui.local ? 194 : 175;
    rect(SIDE_X, top, 208, bottom - top, PANEL);
    char buf[128];
    if (ui.local)
        strcpy(buf, TR("Local game  •  No clock", "Вдвоём  •  Без часов"));
    else if (p->initial_ms > 0)
        snprintf(buf, sizeof(buf), "%d+%d  •  %s  •  %s", p->initial_ms / 60000,
                 p->increment_ms / 1000, speed(p->initial_ms / 60000, p->increment_ms / 1000),
                 p->rated ? TR("Rated", "Рейтинг") : TR("Casual", "Без рейтинга"));
    else
        strcpy(buf, p->rated ? TR("Rated game", "Рейтинговая партия")
                             : TR("Casual game", "Без рейтинга"));
    center(MID_X, top + 5, SMALL, MUTED, buf);
    int rows = ui.local ? 5 : 3;
    int status_y = top + 25 + rows * 20;
    int event = s->live && (p->draw_offer || p->opponent_gone);
    const char *message = ui.hint_until                          ? ui.hint
                          : !ui.local && !s->busy && !s->pending ? s->message
                                                                 : "";
    if (!ui.local && rate_limit(s)) {
        snprintf(buf, sizeof(buf), TR("Try again in %d s", "Повторите через %d с"), rate_limit(s));
        message = buf;
    }
    if (!ui.local && !s->live && !message[0])
        message = TR("Reconnecting…", "Восстанавливаем соединение…");
    if (*message)
        wrap(283, top + 29, 186, rows, ORANGE, message);
    else if (p->expiration_ms > 0) {
        unsigned int age = ui.now - s->clock_at;
        unsigned int max = p->expiration_ms;
        snprintf(buf, sizeof(buf), TR("First move in %u s", "На первый ход %u с"),
                 age < max ? (max - age + 999) / 1000 : 0);
        center(MID_X, top + 38, ITEM, ORANGE, buf);
    } else if (p->ply && p->ply <= REVIEW_PLIES) {
        move_table(p, p->ply, top + 23, rows);
    } else if (p->ply) {
        center(MID_X, top + 36, ITEM, MUTED, p->last);
    } else {
        const char *help = ui.selected >= 0 ? TR("Choose a destination", "Выберите поле для хода")
                           : ui.local || p->turn == s->current.color
                               ? TR("Select a piece to begin", "Выберите фигуру")
                               : TR("Waiting for White", "Ждём ход белых");
        center(MID_X, top + (ui.local ? 58 : 40), BODY, MUTED, help);
    }

    const char *status = ui.local ? (p->turn == 'w' ? TR("White to move", "Ход белых")
                                                    : TR("Black to move", "Ход чёрных"))
                         : p->turn == s->current.color ? TR("Your turn", "Ваш ход")
                                                       : TR("Opponent's turn", "Ход соперника");
    uint32_t color = ui.local || p->turn == s->current.color ? GREEN : FG;
    int reply = 0;
    if (!ui.local && !s->live) {
        status = TR("Reconnecting…", "Подключение…");
        color = ORANGE;
    } else if (!ui.local && (s->busy || s->pending)) {
        status = TR("Waiting for Lichess…", "Ждём ответ Lichess…");
        color = MUTED;
    } else if (event && p->draw_offer && p->draw_offer != s->current.color) {
        status = TR("Draw offered", "Предложена ничья");
        color = ORANGE;
        reply = 1;
    } else if (ui.selected >= 0) {
        snprintf(buf, sizeof(buf), "%c%d  –  %c%d", 'a' + ui.selected % 8, 1 + ui.selected / 8,
                 'a' + ui.cursor % 8, 1 + ui.cursor / 8);
        if (ui.selected == ui.cursor)
            snprintf(buf, sizeof(buf), TR("Selected   %c%d", "Выбрано   %c%d"),
                     'a' + ui.selected % 8, 1 + ui.selected / 8);
        status = buf;
        color = FG;
    } else if (event && p->opponent_gone) {
        status = TR("Opponent left", "Соперник вышел");
        color = ORANGE;
        if (claim_available(s, ui.now))
            reply = 2;
        else if (p->claim_seconds >= 0) {
            snprintf(buf, sizeof(buf), TR("Player left  •  %u s", "Соперник вышел  •  %u с"),
                     (unsigned int)p->claim_seconds - (ui.now - s->presence_at) / 1000);
            status = buf;
        }
    } else if (event && p->draw_offer)
        status = TR("Draw offer sent", "Ничья предложена");
    else if (position_check(p, p->turn)) {
        snprintf(buf, sizeof(buf), TR("%s  •  Check", "%s  •  Шах"), status);
        status = buf;
        color = RED;
    }
    center(MID_X, status_y, ITEM, color, status);
    footer(SIDE_X);
    if (reply) {
        button(283, 248, TRIANGLE,
               reply == 2 ? TR("Claim result", "Выбрать исход") : TR("Reply", "Ответить"));
        if (reply == 1)
            keycap(393, 248, "START", TR("Menu", "Меню"));
    } else if (ui.selected >= 0) {
        if (ui.cursor == ui.selected && ui.show_targets) {
            keycap(281, 248, "L / R", TR("Square", "Поле"));
            button(382, 248, CIRCLE, TR("Cancel", "Отмена"));
        } else {
            const char *verb = ui.cursor == ui.selected                  ? TR("Deselect", "Снять")
                               : ui.targets & (UINT64_C(1) << ui.cursor) ? TR("Move", "Ход")
                                                                         : TR("Select", "Выбрать");
            int x = button(283, 248, CROSS, verb);
            button(x, 248, CIRCLE, TR("Cancel", "Отмена"));
        }
    } else {
        if (!ui.local && p->turn != s->current.color)
            keycap(283, 248, "SELECT", TR("Flip", "Поворот"));
        else
            button(283, 248, CROSS, TR("Select", "Выбрать"));
        keycap(393, 248, "START", TR("Menu", "Меню"));
    }
}
static void promote(const Position *p) {
    text(284, 11, TITLE, FG, TR("Promote pawn", "Превращение"));
    const char *names[] = {TR("Queen", "Ферзь"), TR("Rook", "Ладья"), TR("Bishop", "Слон"),
                           TR("Knight", "Конь")};
    for (int i = 0; i < 4; ++i) {
        int y = 51 + i * 43, focus = i == ui.index;
        if (focus)
            focus_row(SIDE_X, y, 208, 41);
        rect(288, y + 3, 34, 34, themes[ui.theme].light);
        piece(288, y + 3, p->turn == 'w' ? "QRBN"[i] : "qrbn"[i]);
        text(338, y + 10, ITEM, focus ? FG : MUTED, names[i]);
    }
    footer(SIDE_X);
    int x = button(283, 248, CROSS, TR("Choose", "Выбрать"));
    button(x, 248, CIRCLE, TR("Back", "Назад"));
}
void render(const AppState *s) {
    rect(0, 0, 480, 272, BG);
    switch (ui.view) {
    case HOME:
        board_preview();
        home_menu(s);
        break;
    case SETUP:
        setup();
        break;
    case ABOUT:
        about();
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
    case SAVED:
        saved_games_screen();
        break;
    case WAITING:
    case SEARCH:
    case NOTICE:
        network_status(s);
        break;
    case PREFERENCES:
        if (!s->pos.valid || s->pos.ended)
            board_preview();
        else
            board(&s->pos, ui.flipped);
        settings(s);
        break;
    case CONFIRM:
        if (s->pos.valid && !s->pos.ended)
            board(&s->pos, ui.flipped);
        else if (ui.confirm != NEW_GAME) {
            board_preview();
            home_header();
        }
        confirmation(s);
        break;
    case BOARD:
    case PAUSE:
    case PROMOTE:
        if (!s->pos.valid) {
            network_status(s);
            break;
        }
        board(&s->pos, ui.flipped);
        if (ui.view == PAUSE)
            pause_menu(s);
        else if (ui.view == PROMOTE)
            promote(&s->pos);
        else
            game(s);
        break;
    }
}
