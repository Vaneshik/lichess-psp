#ifndef LICHESS_CORE_H
#define LICHESS_CORE_H
#include <stddef.h>

typedef struct {
    char board[64]; /* a1 = 0, h8 = 63; empty = '.' */
    char turn, last[6], status[24], initial[128];
    char white[32], black[32];
    int ply, wtime, btime, valid, ended;
} Position;

typedef struct {
    char id[16], opponent[32], color;
} Game;
int position_fen(Position *p, const char *fen);
int position_move(Position *p, const char *uci);
/* gameFull/gameState are authoritative: reconstruct instead of applying deltas. */
int position_event(Position *p, const char *json, size_t len);
int parse_games(const char *json, Game *games, int cap);
int parse_game_start(const char *json, Game *game);
int json_string(const char *json, const char *key, char *out, size_t cap);
int json_error(const char *json, char *out, size_t cap);
#endif
