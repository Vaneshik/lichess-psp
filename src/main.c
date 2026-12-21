#include "ui.h"
#include <ctype.h>
#include <math.h>
#include <pspaudio.h>
#include <pspctrl.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <psppower.h>
#include <psprtc.h>
#include <psputility_sysparam.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

PSP_MODULE_INFO("PSP Lichess", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER);
/* Leave real user-partition memory for Sony network PRXs, pools and threads. */
PSP_HEAP_SIZE_KB(10 * 1024);
PSP_MAIN_THREAD_STACK_SIZE_KB(128);

int russian;
UI ui = {.view = HOME,
         .tab = TAB_GAME,
         .theme = 1,
         .selected = -1,
         .cursor = 12,
         .show_targets = 1,
         .sound = 1,
         .options = {OPPONENT_HUMAN, 1, 0, 1, 0}};
static LocalGame local_game;
SavedInfo saved_games[SAVED_MAX];
int saved_count, saved_total, replay_loaded = -1;
Position replay_game;
static char saved_key[96];
static View back_view;
static View options_from;
static int options_index;
static int back_index, wait_revision;
static int observed_revision = -1, last_ply = -1, prefs_changed;
static char observed_game[16];
static char expected_offer;
static enum { KEEP_WAITING, GO_BACK, SHOW_FILE_HELP } cancel_action;
static int help_from_network;
static int channel = -1;
enum { MOVE_TONE, END_TONE, MENU_TONE };
static short sounds[3][4096] __attribute__((aligned(64)));

static void audio_init(void) {
    channel = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, 4096, PSP_AUDIO_FORMAT_MONO);
    if (channel < 0)
        return;
    for (int i = 0; i < 4096; ++i) {
        float t = (float)i / 44100, fade = 1 - (float)i / 4096;
        float phase = 6.2831853f * t;
        sounds[MOVE_TONE][i] = (short)(fade * fade * fade *
                                       (7000 * sinf(phase * 420) + 3200 * sinf(phase * 937) +
                                        2300 * sinf(phase * 1660)));
        sounds[END_TONE][i] = (short)(fade * (6200 * sinf(phase * 660) + 4800 * sinf(phase * 990)));
        if (i < 1400) {
            float envelope = 1 - (float)i / 1400;
            sounds[MENU_TONE][i] = (short)(1900 * envelope * envelope * sinf(phase * 935));
        }
    }
}
static void sound(int tone) {
    if (ui.sound && channel >= 0)
        sceAudioOutput(channel, PSP_AUDIO_VOLUME_MAX, sounds[tone]);
}
static unsigned int milliseconds(void) {
    return (unsigned int)(sceKernelGetSystemTimeWide() / 1000);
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
static void load_config(void) {
    FILE *f = fopen("config.ini", "rb");
    if (!f)
        return;
    char line[1200];
    while (fgets(line, sizeof(line), f)) {
        char *key = line;
        if (!strncmp(key, "\xef\xbb\xbf", 3))
            key += 3;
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
        if (!strcmp(key, "token")) {
            if (valid_token(value))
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
static void load_preferences(void) {
    int setting;
    if (sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_BUTTON_SWAP, &setting) == 0)
        ui.circle_confirm = setting == 0;
    if (sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_TIME_FORMAT, &setting) == 0)
        ui.twelve_hour = setting == PSP_SYSTEMPARAM_TIME_FORMAT_12HR;
    russian = 0;
    FILE *f = fopen("preferences.ini", "rb");
    if (!f)
        return;
    int theme, targets, flip, sound_on, language;
    if (fscanf(f, "theme=%d targets=%d auto_flip=%d sound=%d", &theme, &targets, &flip,
               &sound_on) == 4 &&
        theme >= 0 && theme < THEME_COUNT) {
        ui.theme = theme;
        ui.show_targets = !!targets;
        ui.auto_flip = !!flip;
        ui.sound = !!sound_on;
        if (fscanf(f, " russian=%d", &language) == 1)
            russian = language == 1;
    }
    fclose(f);
}
static int save_preferences(void) {
    if (!prefs_changed)
        return 1;
    FILE *f = fopen("preferences.ini", "wb");
    if (!f)
        return 0;
    int written = fprintf(f, "theme=%d\ntargets=%d\nauto_flip=%d\nsound=%d\nrussian=%d\n", ui.theme,
                          ui.show_targets, ui.auto_flip, ui.sound, russian);
    prefs_changed = fclose(f) != 0 || written < 0;
    return !prefs_changed;
}
static void deselect(void) {
    ui.selected = -1;
    ui.targets = 0;
}
static void show(View view, int index) {
    if (view != REVIEW)
        ui.autoplay = 0;
    ui.view = view;
    ui.index = index;
    ui.hint_until = 0;
    if (view != PROMOTE)
        deselect();
}
static void home(void) {
    ui.tab = TAB_GAME;
    show(HOME, 0);
}
static void hint(const char *message) {
    snprintf(ui.hint, sizeof(ui.hint), "%s", message);
    ui.hint_until = ui.now + 2400;
}
static void notice(const char *message, View back, int index) {
    back_view = back;
    back_index = index;
    show(NOTICE, 0);
    snprintf(ui.hint, sizeof(ui.hint), "%s", message);
}
static void store_preferences(void) {
    if (!save_preferences())
        notice(TR("Settings changed, but could not save preferences.ini.",
                  "Не удалось записать preferences.ini. Настройки действуют до выхода."),
               ui.view, ui.index);
}
static void new_online(int opponent) {
    options_from = ui.view;
    options_index = ui.index;
    ui.options.opponent = opponent;
    show(OPTIONS, CLOCK_TYPE);
}
static void go_menu(const AppState *s, Action focus) {
    if (focus == NEW_GAME)
        ui.tab = TAB_GAME;
    show(s->pos.valid && !s->pos.ended ? PAUSE : HOME, 0);
    MenuItem items[8];
    int count = menu_items(s, items);
    for (int i = 0; i < count; ++i)
        if (items[i].action == focus)
            ui.index = i;
}
static void new_local(void) {
    local_start(&local_game);
    ui.local = 1;
    ui.flipped = 0;
    ui.cursor = 12;
    ui.moved_at = 0;
    show(BOARD, 0);
}
static void ask(Action action, const AppState *s) {
    ui.confirm = action;
    expected_offer = s->pos.draw_offer;
    back_view = ui.view;
    back_index = ui.index;
    int destructive = action == SIGN_OUT || action == RESIGN || action == ABORT ||
                      action == END_LOCAL || action == RESTART || action == QUIT ||
                      action == DELETE_SAVED;
    show(CONFIRM, destructive);
}
static void start_request(int type, int index, const AppState *s) {
    if (type == CMD_NEW_GAME ? submit_game(&ui.options) : submit(type, index, NULL)) {
        ui.request = type;
        wait_revision = s->revision;
        back_view = ui.view;
        back_index = ui.index;
        ui.started = ui.now;
        show(WAITING, 0);
    } else
        notice(s->network_failed ? s->message : TR("Waiting for Lichess.", "Ждём ответ Lichess."),
               ui.view, ui.index);
}
static void request_done(const AppState *s) {
    if (cancel_action != KEEP_WAITING) {
        int file_help = cancel_action == SHOW_FILE_HELP;
        cancel_action = KEEP_WAITING;
        if (file_help && !s->connected) {
            show(SETUP, 0);
            return;
        }
        if (ui.request == CMD_CONNECT) {
            go_menu(s, s->connected ? NEW_GAME : CONNECT);
            return;
        }
        if (ui.request == CMD_LIST || ui.request == CMD_DIAGNOSTIC) {
            show(back_view, back_index);
            return;
        }
    }
    if (ui.request == CMD_SIGN_OUT) {
        if (s->message[0])
            notice(s->message, HOME, 0);
        else
            home();
        return;
    }
    if (ui.request == CMD_CONNECT || ui.request == CMD_LIST) {
        if (!s->listed)
            notice(s->message, ui.request == CMD_CONNECT ? HOME : back_view, back_index);
        else if (ui.request == CMD_CONNECT && !s->game_count)
            home();
        else
            show(CURRENT, 0);
        if (ui.request == CMD_CONNECT && s->save_failed && s->listed)
            notice(TR("Signed in for now. Could not save your login on the memory card.",
                      "Вы вошли до выхода из игры. Не удалось сохранить вход на карте памяти."),
                   ui.view, ui.index);
    } else if (ui.request == CMD_DIAGNOSTIC)
        notice(s->message, back_view, back_index);
    else if (s->current.id[0] && (s->revision != wait_revision || !s->pos.ended)) {
        ui.flipped = s->current.color == 'b';
        ui.cursor = ui.flipped ? 52 : 12;
        ui.moved_at = 0;
        show(BOARD, 0);
    } else
        notice(s->message, HOME, 0);
}
static void update(const AppState *s) {
    if (ui.local || ui.replay)
        return;
    if ((ui.view == WAITING || ui.view == SEARCH) && !s->busy) {
        if (s->searching)
            show(SEARCH, 0);
        else
            request_done(s);
    }
    if (!s->current.id[0] && (ui.view == BOARD || ui.view == PAUSE || ui.view == PROMOTE)) {
        notice(s->message, HOME, 0);
        return;
    }
    if (s->revision == observed_revision)
        return;
    observed_revision = s->revision;
    int changed = strcmp(s->current.id, observed_game);
    if (changed) {
        snprintf(observed_game, sizeof(observed_game), "%s", s->current.id);
        last_ply = -1;
    }
    if (s->pos.valid && (s->pos.ply != last_ply || s->pos.ended)) {
        int moved = last_ply >= 0 && s->pos.ply == last_ply + 1;
        if (moved)
            ui.moved_at = ui.now;
        if (s->pos.ended || moved)
            sound(s->pos.ended ? END_TONE : MOVE_TONE);
        deselect();
        ui.hint_until = 0;
        if (ui.view == PROMOTE || s->pos.ended)
            show(BOARD, 0);
    }
    last_ply = s->pos.valid ? s->pos.ply : -1;
    if (ui.view == PAUSE)
        ui.index = 0;
    if (ui.view == CONFIRM &&
        ((ui.confirm == CLAIM && !claim_available(s, ui.now)) ||
         (ui.confirm == RESPOND && !s->pos.draw_offer) ||
         (ui.confirm == OFFER && s->pos.draw_offer) || (ui.confirm == ABORT && s->pos.ply >= 2)))
        show(BOARD, 0);
}
static void navigate(unsigned int key, int count) {
    if (count < 1 || ui.index >= count)
        ui.index = 0;
    if (count > 0) {
        if (key & PSP_CTRL_UP)
            ui.index = (ui.index + count - 1) % count;
        else if (key & PSP_CTRL_DOWN)
            ui.index = (ui.index + 1) % count;
    }
}
/* Identifies a finished game, so one game is saved only once. */
static void review_key(const AppState *s, char *key, size_t cap) {
    const Position *p = &s->pos;
    snprintf(key, cap, "%s|%s|%s|%d|%s", ui.local ? "local" : s->current.id, p->white, p->black,
             p->ply, p->ply ? p->moves[p->ply - 1] : "");
}
static void load_preview(void) {
    if (ui.index < 0 || ui.index >= saved_count || replay_loaded == ui.index)
        return;
    SavedInfo info;
    replay_loaded =
        saved_load(SAVED_DIR, saved_games[ui.index].file, &replay_game, &info) ? ui.index : -1;
}
static void open_saved(int index) {
    ui.replay = 0;
    saved_count = saved_list(SAVED_DIR, saved_games, SAVED_MAX, &saved_total);
    replay_loaded = -1;
    show(SAVED, index < saved_count ? index : saved_count > 0 ? saved_count - 1 : 0);
    load_preview();
}
static void save_review(const AppState *s) {
    const Position *p = &s->pos;
    char key[sizeof(saved_key)];
    review_key(s, key, sizeof(key));
    ui.request = CMD_NONE;
    if (!strcmp(key, saved_key)) {
        notice(TR("This game is already saved.", "Эта партия уже сохранена."), REVIEW, ui.index);
        return;
    }
    ScePspDateTime t;
    memset(&t, 0, sizeof(t));
    sceRtcGetCurrentClockLocalTime(&t);
    char stamp[48], date[32], site[48] = "PSP";
    snprintf(stamp, sizeof(stamp), "%04u%02u%02u-%02u%02u%02u", (unsigned)t.year,
             (unsigned)t.month, (unsigned)t.day, (unsigned)t.hour, (unsigned)t.minute,
             (unsigned)t.second);
    snprintf(date, sizeof(date), "%04u.%02u.%02u", (unsigned)t.year, (unsigned)t.month,
             (unsigned)t.day);
    if (!ui.local && s->current.id[0])
        snprintf(site, sizeof(site), "https://lichess.org/%s", s->current.id);
    const char *white = ui.local ? TR("White", "Белые") : p->white;
    const char *black = ui.local ? TR("Black", "Чёрные") : p->black;
    if (saved_write(SAVED_DIR, stamp, date, p, white, black, site)) {
        snprintf(saved_key, sizeof(saved_key), "%s", key);
        ui.review_saved = 1;
        sound(MENU_TONE);
        notice(TR("Game saved. Watch it in Play > Saved games.",
                  "Партия сохранена. Смотрите её в разделе Игра > Сохранённые партии."),
               REVIEW, ui.index);
    } else
        notice(TR("Could not save the game on the memory stick.",
                  "Не удалось сохранить партию на карте памяти."),
               REVIEW, ui.index);
}
static void review_input(unsigned int key, const AppState *s) {
    const Position *p = &s->pos;
    if (key & (PSP_CTRL_CIRCLE | PSP_CTRL_START)) {
        if (ui.replay) {
            ui.replay = 0;
            show(SAVED, replay_loaded >= 0 ? replay_loaded : 0);
        } else
            show(BOARD, 0);
        return;
    }
    if (key & PSP_CTRL_SELECT) {
        ui.flipped = !ui.flipped;
        return;
    }
    if (key & PSP_CTRL_CROSS) {
        ui.autoplay = !ui.autoplay;
        if (ui.autoplay && ui.index >= p->ply)
            ui.index = 0;
        ui.autoplay_at = ui.now + 700;
        return;
    }
    if ((key & PSP_CTRL_SQUARE) && !ui.replay) {
        ui.autoplay = 0;
        save_review(s);
        return;
    }
    int before = ui.index;
    if (key & PSP_CTRL_UP)
        ui.index = 0;
    else if (key & PSP_CTRL_DOWN)
        ui.index = p->ply;
    else if ((key & (PSP_CTRL_LEFT | PSP_CTRL_LTRIGGER)) && ui.index > 0)
        --ui.index;
    else if ((key & (PSP_CTRL_RIGHT | PSP_CTRL_RTRIGGER)) && ui.index < p->ply)
        ++ui.index;
    if (ui.index != before)
        ui.autoplay = 0;
}
static void saved_input(unsigned int key, const AppState *s) {
    navigate(key, saved_count);
    load_preview();
    if (key & PSP_CTRL_CIRCLE) {
        go_menu(s, SAVED_GAMES);
        return;
    }
    if (!saved_count)
        return;
    if ((key & PSP_CTRL_CROSS) && replay_loaded == ui.index) {
        ui.replay = 1;
        ui.flipped = 0;
        ui.review_saved = 1;
        show(REVIEW, 0);
    } else if (key & PSP_CTRL_CROSS)
        notice(TR("This saved game cannot be read.", "Не удалось прочитать эту партию."), SAVED,
               ui.index);
    else if (key & PSP_CTRL_TRIANGLE)
        ask(DELETE_SAVED, s);
}
static void menu_input(unsigned int key, const AppState *s) {
    if (ui.view == HOME && (key & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT))) {
        int step = key & PSP_CTRL_LEFT ? -1 : 1;
        ui.tab = (ui.tab + step + TAB_COUNT) % TAB_COUNT;
        show(HOME, 0);
        sound(MENU_TONE);
        return;
    }
    if (ui.view == HOME && (key & PSP_CTRL_CIRCLE)) {
        if (ui.tab == TAB_GAME)
            ask(QUIT, s);
        else
            home();
        return;
    }
    if (ui.view == HOME && (key & PSP_CTRL_SELECT)) {
        russian ^= 1;
        prefs_changed = 1;
        store_preferences();
        return;
    }
    MenuItem items[8];
    int count = menu_items(s, items);
    int previous = ui.index;
    navigate(key, count);
    if (ui.view == HOME && ui.index != previous)
        sound(MENU_TONE);
    if (ui.view == PAUSE && (key & (PSP_CTRL_CIRCLE | PSP_CTRL_START))) {
        show(BOARD, 0);
        return;
    }
    if (!(key & PSP_CTRL_CROSS))
        return;
    Action action = items[ui.index].action;
    switch (action) {
    case CONNECT:
        start_request(CMD_CONNECT, 0, s);
        break;
    case NEW_GAME:
    case PLAY_AI:
        new_online(action == PLAY_AI ? OPPONENT_AI : OPPONENT_HUMAN);
        break;
    case LIST:
        start_request(CMD_LIST, 0, s);
        break;
    case RESUME:
        show(BOARD, 0);
        break;
    case START_LOCAL:
        new_local();
        break;
    case CONFIGURE:
        show(PREFERENCES, 0);
        break;
    case CHANGE_LANGUAGE:
        russian ^= 1;
        prefs_changed = 1;
        store_preferences();
        break;
    case CHECK_NETWORK:
        start_request(CMD_DIAGNOSTIC, 0, s);
        break;
    case FILE_LOGIN:
        help_from_network = 1;
        show(SETUP, 0);
        break;
    case INFO:
        show(ABOUT, 0);
        break;
    case GUIDE:
        show(CONTROLS, 0);
        break;
    case SAVED_GAMES:
        open_saved(0);
        break;
    default:
        ask(action, s);
        break;
    }
}
static void confirm_input(unsigned int key, const AppState *s) {
    int alternative = ui.confirm == RESPOND || ui.confirm == CLAIM;
    if (!alternative && (key & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT)))
        ui.index = (key & PSP_CTRL_RIGHT) != 0;
    if ((key & PSP_CTRL_CIRCLE) || (!alternative && ui.index == 1 && (key & PSP_CTRL_CROSS))) {
        show(back_view, back_index);
        return;
    }
    if (!(key & PSP_CTRL_CROSS) && !(alternative && (key & PSP_CTRL_SQUARE)))
        return;
    switch (ui.confirm) {
    case SIGN_OUT:
        start_request(CMD_SIGN_OUT, 0, s);
        break;
    case NEW_GAME:
        start_request(CMD_NEW_GAME, 0, s);
        break;
    case RESTART:
        new_local();
        break;
    case END_LOCAL:
        ui.local = 0;
        home();
        break;
    case QUIT:
        running = 0;
        break;
    case DELETE_SAVED:
        if (back_index < saved_count && saved_delete(SAVED_DIR, saved_games[back_index].file))
            open_saved(back_index);
        else {
            open_saved(back_index);
            notice(TR("Could not delete the saved game.", "Не удалось удалить партию."), SAVED,
                   ui.index);
        }
        break;
    default: {
        int command = CMD_DRAW;
        if (ui.confirm == ABORT)
            command = CMD_ABORT;
        else if (ui.confirm == RESIGN)
            command = CMD_RESIGN;
        else if (ui.confirm == RESPOND && (key & PSP_CTRL_SQUARE))
            command = CMD_DECLINE;
        else if (ui.confirm == CLAIM)
            command = key & PSP_CTRL_SQUARE ? CMD_CLAIM_DRAW : CMD_CLAIM_WIN;
        show(BOARD, 0);
        if (!submit(command, expected_offer, NULL))
            hint(TR("Waiting for Lichess", "Ждём ответ Lichess"));
        break;
    }
    }
}
static void options_input(unsigned int key, const AppState *s) {
    navigate(key, SIDE + 1);
    if (key & PSP_CTRL_CIRCLE) {
        show(options_from, options_index);
        return;
    }
    if (key & PSP_CTRL_CROSS) {
        ask(NEW_GAME, s);
        return;
    }
    int step = key & PSP_CTRL_LEFT ? -1 : key & PSP_CTRL_RIGHT ? 1 : 0;
    if (!step)
        return;
    GameOptions *o = &ui.options;
    switch (ui.index) {
    case CLOCK_TYPE:
        o->clock = (o->clock + step + CLOCK_PRESET_COUNT) % CLOCK_PRESET_COUNT;
        break;
    case STRENGTH:
        if (o->opponent == OPPONENT_AI)
            o->level = (o->level - 1 + step + 8) % 8 + 1;
        else
            o->rated ^= 1;
        break;
    case SIDE:
        o->color = (o->color + step + 3) % 3;
        break;
    }
}
static void preferences_input(unsigned int key, const AppState *s) {
    int playing = s->pos.valid && !s->pos.ended;
    navigate(key, playing ? PROFILE : PROFILE + 1);
    if (key & (PSP_CTRL_CIRCLE | PSP_CTRL_START)) {
        go_menu(s, CONFIGURE);
        store_preferences();
        return;
    }
    int step = key & PSP_CTRL_LEFT ? -1 : key & (PSP_CTRL_RIGHT | PSP_CTRL_CROSS) ? 1 : 0;
    if (!step)
        return;
    if (ui.index < PROFILE)
        prefs_changed = 1;
    switch (ui.index) {
    case THEME:
        ui.theme = (ui.theme + step + THEME_COUNT) % THEME_COUNT;
        break;
    case TARGETS:
        ui.show_targets ^= 1;
        break;
    case AUTO_FLIP:
        ui.auto_flip ^= 1;
        break;
    case SOUND:
        ui.sound ^= 1;
        sound(MENU_TONE);
        break;
    case PROFILE:
        if (!s->busy && wifi_profile + step > 0 && wifi_profile + step <= 100)
            wifi_profile += step;
        break;
    }
}
static void play_move(char promotion) {
    char move[6] = {(char)('a' + ui.selected % 8),
                    (char)('1' + ui.selected / 8),
                    (char)('a' + ui.cursor % 8),
                    (char)('1' + ui.cursor / 8),
                    promotion,
                    0};
    show(BOARD, 0);
    if (ui.local) {
        if (!local_play(&local_game, move)) {
            hint(TR("Illegal move", "Так пойти нельзя"));
            return;
        }
        const Position *p = &local_game.pos;
        sound(p->ended ? END_TONE : MOVE_TONE);
        ui.moved_at = ui.now;
        if (ui.auto_flip && !p->ended) {
            ui.flipped = p->turn == 'b';
            ui.cursor = ui.flipped ? 52 : 12;
            ui.moved_at = 0;
        }
    } else if (!submit(CMD_MOVE, 0, move))
        hint(TR("Waiting for Lichess", "Ждём ответ Lichess"));
}
static void board_input(unsigned int key, const AppState *s) {
    const Position *p = &s->pos;
    if (key & PSP_CTRL_SELECT) {
        ui.flipped = !ui.flipped;
        return;
    }
    if (p->ended) {
        if ((key & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER)) && p->ply && p->ply <= REVIEW_PLIES) {
            ui.moved_at = 0;
            char key_text[sizeof(saved_key)];
            review_key(s, key_text, sizeof(key_text));
            ui.review_saved = !strcmp(key_text, saved_key);
            show(REVIEW, key & PSP_CTRL_LTRIGGER ? p->ply - 1 : 0);
        } else if (key & (PSP_CTRL_CIRCLE | PSP_CTRL_START)) {
            ui.local = 0;
            home();
        } else if (key & PSP_CTRL_CROSS) {
            if (ui.local)
                new_local();
            else
                new_online(p->ai ? OPPONENT_AI : OPPONENT_HUMAN);
        }
        return;
    }
    if (!p->valid)
        return;
    if (key & PSP_CTRL_START) {
        show(PAUSE, 0);
        return;
    }
    if (key & PSP_CTRL_TRIANGLE) {
        if (p->draw_offer && p->draw_offer != s->current.color)
            ask(RESPOND, s);
        else if (claim_available(s, ui.now))
            ask(CLAIM, s);
        return;
    }
    if (ui.show_targets && (ui.local || (s->live && p->turn == s->current.color)) &&
        (key & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER))) {
        int step = (key & PSP_CTRL_RTRIGGER) ? 1 : -1;
        if (ui.flipped)
            step = -step;
        for (int i = 1; i <= 64; ++i) {
            int sq = (ui.cursor + step * i + 64) % 64;
            if (ui.selected >= 0 ? (ui.targets & (UINT64_C(1) << sq)) : position_targets(p, sq)) {
                ui.cursor = sq;
                break;
            }
        }
        ui.hint_until = 0;
        return;
    }
    int row = ui.cursor / 8, col = ui.cursor % 8, step = ui.flipped ? -1 : 1;
    if (key & PSP_CTRL_LEFT)
        col -= step;
    if (key & PSP_CTRL_RIGHT)
        col += step;
    if (key & PSP_CTRL_UP)
        row += step;
    if (key & PSP_CTRL_DOWN)
        row -= step;
    if (row >= 0 && row < 8 && col >= 0 && col < 8)
        ui.cursor = row * 8 + col;
    ui.hint_until = 0;
    if (key & PSP_CTRL_CIRCLE) {
        if (ui.selected >= 0)
            ui.cursor = ui.selected;
        deselect();
        return;
    }
    if (!(key & PSP_CTRL_CROSS))
        return;
    if (!ui.local && (s->busy || s->pending || !s->live)) {
        hint(TR("Waiting for Lichess", "Ждём ответ Lichess"));
        return;
    }
    if (!ui.local && p->turn != s->current.color) {
        hint(TR("Wait for your turn", "Сейчас ход соперника"));
        return;
    }
    char piece = p->board[ui.cursor];
    if (ui.cursor == ui.selected) {
        deselect();
    } else if (piece != '.' && (isupper((unsigned char)piece) ? 'w' : 'b') == p->turn) {
        ui.targets = position_targets(p, ui.cursor);
        ui.selected = ui.targets ? ui.cursor : -1;
        if (!ui.targets)
            hint(TR("This piece cannot move", "У этой фигуры нет ходов"));
    } else if (ui.selected < 0)
        hint(TR("Select one of your pieces", "Выберите свою фигуру"));
    else if (!(ui.targets & (UINT64_C(1) << ui.cursor)))
        hint(TR("Illegal move. Choose another square.", "Так пойти нельзя. Выберите другое поле."));
    else if (tolower((unsigned char)p->board[ui.selected]) == 'p' &&
             (ui.cursor / 8 == 0 || ui.cursor / 8 == 7))
        show(PROMOTE, 0);
    else
        play_move(0);
}
static void input(unsigned int key, const AppState *s) {
    if (!key)
        return;
    /* Keep Cross and Circle as the logical confirm/back actions in the handlers. */
    if (ui.circle_confirm) {
        unsigned int face = key & (PSP_CTRL_CROSS | PSP_CTRL_CIRCLE);
        if (face == PSP_CTRL_CROSS || face == PSP_CTRL_CIRCLE)
            key ^= PSP_CTRL_CROSS | PSP_CTRL_CIRCLE;
    }
    if (ui.view == WAITING) {
        if (s->request_cancelable && (key & PSP_CTRL_CIRCLE)) {
            cancel_action = GO_BACK;
            cancel_request();
        } else if (s->login.username[0] && (key & (PSP_CTRL_CROSS | PSP_CTRL_SQUARE))) {
            state_lock();
            if (app.login.username[0] && !app.login.choice)
                app.login.choice = (key & PSP_CTRL_CROSS) ? LOGIN_SAVE : LOGIN_ONCE;
            state_unlock();
        } else if (s->login.address[0] && (key & PSP_CTRL_SQUARE)) {
            cancel_action = SHOW_FILE_HELP;
            cancel_request();
        }
        return;
    }
    if (ui.view == SEARCH) {
        if (key & PSP_CTRL_CIRCLE)
            start_request(CMD_CANCEL_SEARCH, 0, s);
        return;
    }
    if ((key & PSP_CTRL_SQUARE) && !ui.local && s->connected &&
        (ui.view == BOARD || ui.view == HOME || ui.view == CURRENT || ui.view == PAUSE)) {
        start_request(CMD_LIST, 0, s);
        return;
    }
    switch (ui.view) {
    case HOME:
    case PAUSE:
        menu_input(key, s);
        break;
    case BOARD:
        board_input(key, s);
        break;
    case REVIEW:
        review_input(key, s);
        break;
    case SAVED:
        saved_input(key, s);
        break;
    case PREFERENCES:
        preferences_input(key, s);
        break;
    case OPTIONS:
        options_input(key, s);
        break;
    case CONFIRM:
        confirm_input(key, s);
        break;
    case PROMOTE:
        navigate(key, 4);
        if (key & PSP_CTRL_CIRCLE)
            ui.view = BOARD;
        else if (key & PSP_CTRL_CROSS)
            play_move("qrbn"[ui.index]);
        break;
    case CONTROLS:
        if (key & (PSP_CTRL_CIRCLE | PSP_CTRL_CROSS | PSP_CTRL_START))
            go_menu(s, GUIDE);
        break;
    case ABOUT:
        if (key & (PSP_CTRL_CIRCLE | PSP_CTRL_CROSS | PSP_CTRL_START))
            go_menu(s, INFO);
        break;
    case SETUP:
        if (key & PSP_CTRL_CIRCLE) {
            go_menu(s, help_from_network ? FILE_LOGIN : CONNECT);
            help_from_network = 0;
        } else if (key & PSP_CTRL_TRIANGLE)
            start_request(CMD_DIAGNOSTIC, 0, s);
        break;
    case CURRENT:
        navigate(key, s->game_count);
        if (key & PSP_CTRL_CIRCLE)
            go_menu(s, LIST);
        else if (key & PSP_CTRL_CROSS) {
            if (s->game_count)
                start_request(CMD_OPEN, ui.index, s);
            else if (s->pos.valid && !s->pos.ended)
                show(BOARD, 0);
            else
                new_online(OPPONENT_HUMAN);
        }
        break;
    case NOTICE:
        if (ui.request == CMD_CONNECT && !s->connected && (key & PSP_CTRL_SQUARE))
            show(SETUP, 0);
        else if (ui.request == CMD_CONNECT && !s->connected && (key & PSP_CTRL_CROSS)) {
            if (!s->cooldown_until || (int)(ui.now - s->cooldown_until) >= 0)
                start_request(CMD_CONNECT, 0, s);
        } else if (key & (PSP_CTRL_CIRCLE | PSP_CTRL_CROSS))
            show(back_view, back_index);
        break;
    default:
        break;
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
    if (!draw_init()) {
        pspDebugScreenPrintf("Cannot load Lichess PSP artwork. Reinstall EBOOT.PBP.");
        sceKernelSleepThreadCB();
        return 1;
    }
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
    load_config();
    load_login();
    load_preferences();
    audio_init();
    network_start();
    unsigned int previous = 0, repeat_at = 0, drawn_at = 0;
    View last_view = HOME;
    AppState last = {0};
    while (running) {
        AppState snapshot;
        state_lock();
        snapshot = app;
        state_unlock();
        ui.now = milliseconds();
        if (ui.local)
            snapshot.pos = local_game.pos;
        if (ui.replay)
            snapshot.pos = replay_game;
        update(&snapshot);
        SceCtrlData pad;
        sceCtrlPeekBufferPositive(&pad, 1);
        unsigned int pressed = pad.Buttons & ~previous,
                     arrows = pad.Buttons &
                              (PSP_CTRL_UP | PSP_CTRL_DOWN | PSP_CTRL_LEFT | PSP_CTRL_RIGHT);
        if (ui.view == REVIEW || ui.view == BOARD)
            arrows |= pad.Buttons & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER);
        if (arrows && !(pressed & arrows) && (int)(ui.now - repeat_at) >= 0)
            pressed |= arrows;
        if (pressed & arrows)
            repeat_at = ui.now + ((pad.Buttons & ~previous) & arrows ? 350 : 130);
        previous = pad.Buttons;
        input(pressed, &snapshot);
        if (ui.local)
            snapshot.pos = local_game.pos;
        if (ui.replay)
            snapshot.pos = replay_game;
        int stepped = 0;
        if (ui.view == REVIEW && ui.autoplay && (int)(ui.now - ui.autoplay_at) >= 0) {
            if (ui.index < snapshot.pos.ply) {
                ++ui.index;
                sound(MOVE_TONE);
                stepped = 1;
            }
            ui.autoplay = ui.index < snapshot.pos.ply;
            ui.autoplay_at = ui.now + 1000;
        }
        int animated =
            (ui.view == WAITING && !snapshot.login.address[0] && !snapshot.login.username[0]) ||
            ui.view == SEARCH || ui.now - ui.moved_at < 160;
        int timed = (!ui.local && !snapshot.pos.ended &&
                     (ui.view == BOARD ||
                      (snapshot.pos.valid &&
                       (ui.view == PAUSE || ui.view == PREFERENCES || ui.view == CONFIRM)))) ||
                    ui.hint_until || (ui.view == NOTICE && snapshot.cooldown_until);
        if (!drawn_at || pressed || animated || stepped || last_view != ui.view ||
            memcmp(&snapshot, &last, sizeof(snapshot)) || (timed && ui.now - drawn_at >= 100) ||
            (ui.view == HOME && ui.now - drawn_at >= 1000) ||
            (snapshot.login.address[0] && ui.now - drawn_at >= 1000)) {
            if (ui.hint_until && (int)(ui.now - ui.hint_until) >= 0)
                ui.hint_until = 0;
            render(&snapshot);
            present();
            last = snapshot;
            last_view = ui.view;
            drawn_at = ui.now;
        }
        sceDisplayWaitVblankStart();
        scePowerTick(PSP_POWER_TICK_ALL);
    }
    if (channel >= 0)
        sceAudioChRelease(channel);
    sceKernelExitGame();
    return 0;
}
