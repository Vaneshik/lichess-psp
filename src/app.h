#ifndef LICHESS_APP_H
#define LICHESS_APP_H
#include "core.h"
#include "game_options.h"
#include <pspkernel.h>
typedef struct {
    Position pos;
    Game games[8], current;
    int game_count, connected, busy, pending, revision, searching, listed, live;
    unsigned int clock_at, cooldown_until, presence_at;
    int request_active, request_cancelable, network_failed;
    unsigned int request_started;
    char request_phase[24];
    char account[32], message[96];
} AppState;
enum {
    CMD_NONE,
    CMD_CONNECT,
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
void state_lock(void);
void state_unlock(void);
int submit(int type, int index, const char *move);
int submit_game(const GameOptions *options);
void network_start(void);
void cancel_request(void);
static inline int claim_available(const AppState *s, unsigned int now) {
    return s->live && s->pos.opponent_gone && s->pos.claim_seconds >= 0 &&
           (now - s->presence_at) / 1000 >= (unsigned int)s->pos.claim_seconds;
}
#endif
