#ifndef LICHESS_APP_H
#define LICHESS_APP_H
#include "core.h"
#include "game_options.h"
#include "third_party/qrcodegen.h"
#include <pspkernel.h>

#define QR_VERSION 12
#define SAVED_LOGIN "login.token"
enum { LOGIN_WAIT, LOGIN_ONCE, LOGIN_SAVE };
typedef struct {
    uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(QR_VERSION)];
    char address[24], username[32];
    unsigned int until;
    int choice;
} LoginPrompt;
typedef struct {
    Position pos;
    Game games[8], current;
    int game_count, connected, busy, pending, revision, searching, listed, live;
    unsigned int clock_at, cooldown_until, presence_at;
    int request_active, request_cancelable, network_failed;
    unsigned int request_started;
    char request_phase[48];
    char account[32], message[192];
    LoginPrompt login;
    int saved_login, save_failed;
} AppState;
enum {
    CMD_NONE,
    CMD_CONNECT,
    CMD_SIGN_OUT,
    CMD_LIST,
    CMD_OPEN,
    CMD_MOVE,
    CMD_NEW_GAME,
    CMD_RESIGN,
    CMD_DIAGNOSTIC,
    CMD_CANCEL_SEARCH,
    CMD_ABORT,
    CMD_DRAW,
    CMD_DECLINE,
    CMD_CLAIM_WIN,
    CMD_CLAIM_DRAW
};
typedef struct {
    int type, index;
    char move[6];
    GameOptions options;
} Command;
extern AppState app;
extern volatile int running;
extern char access_token[1024];
extern int wifi_profile;
extern int diagnostics;
extern int russian;
#define TR(en, ru) (russian ? (ru) : (en))
void state_lock(void);
void state_unlock(void);
int submit(int type, int index, const char *move);
int submit_game(const GameOptions *options);
void network_start(void);
void cancel_request(void);
int request_stopped(void);
const char *sign_in_form(char *form, size_t capacity);
int valid_token(const char *token);
void load_login(void);
static inline int claim_available(const AppState *s, unsigned int now) {
    return s->live && s->pos.opponent_gone && s->pos.claim_seconds >= 0 &&
           (now - s->presence_at) / 1000 >= (unsigned int)s->pos.claim_seconds;
}
#endif
