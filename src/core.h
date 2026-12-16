#ifndef LICHESS_CORE_H
#define LICHESS_CORE_H
#include <stddef.h>
#include <stdint.h>

/* Review storage is bounded independently of live play and stream decoding. */
#define REVIEW_PLIES 1024
typedef struct {
    char board[64]; /* a1 = 0, h8 = 63; empty = '.' */
    char turn, last[6], status[24], initial[128];
    char winner, draw_offer, reason[24];
    char white[32], black[32];
    int white_rating, black_rating, rated, ai, initial_ms, increment_ms, expiration_ms;
    int opponent_gone, claim_seconds;
    int ply, fullmove, halfmove, castles, ep, wtime, btime, valid, ended;
    char moves[REVIEW_PLIES][6];
} Position;

typedef struct {
    char id[16], opponent[32], color, fen[128], last[6];
    int my_turn, seconds_left;
} Game;
typedef struct {
    Position pos;
    /* A capture or pawn move resets the 50-move and repetition counts. */
    unsigned char history[101][67];
} LocalGame;

int position_fen(Position *p, const char *fen);
int position_move(Position *p, const char *uci);
int position_review(const Position *game, int ply, Position *frame);
typedef char MoveText[10];
int position_notation(const Position *game, int first, int count, MoveText *moves);
int position_check(const Position *p, char color);
uint64_t position_targets(const Position *p, int from);
void local_start(LocalGame *game);
int local_play(LocalGame *game, const char *move);
enum { GAME_UPDATED = 1, PRESENCE_UPDATED };
/* gameFull/gameState are authoritative. Presence events leave the clocks alone. */
int position_event(Position *p, const char *json, size_t len);
int parse_games(const char *json, Game *games, int cap);
int parse_game_start(const char *json, Game *game);
int json_string(const char *json, const char *key, char *out, size_t cap);
int json_error(const char *json, char *out, size_t cap);
#endif
