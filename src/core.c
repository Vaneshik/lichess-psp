#include "core.h"
#define JSMN_STATIC
#include "jsmn.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *s;
    jsmntok_t t[2048];
    int n;
} Json;
static int parse(Json *j, const char *s, size_t len) {
    jsmn_parser parser;
    jsmn_init(&parser);
    j->s = s;
    j->n = jsmn_parse(&parser, s, len, j->t, 2048);
    return j->n > 0 && j->t[0].type == JSMN_OBJECT;
}
static int skip(const Json *j, int i) {
    int end = j->t[i].end;
    for (++i; i < j->n && j->t[i].start < end; ++i) {
    }
    return i;
}
static int eq(const Json *j, int i, const char *s) {
    return i >= 0 && j->t[i].end - j->t[i].start == (int)strlen(s) &&
           !strncmp(j->s + j->t[i].start, s, strlen(s));
}
static int field(const Json *j, int obj, const char *key) {
    if (obj < 0 || j->t[obj].type != JSMN_OBJECT)
        return -1;
    for (int i = obj + 1; i < j->n && j->t[i].start < j->t[obj].end;) {
        int value = i + 1;
        if (value >= j->n)
            return -1;
        if (eq(j, i, key))
            return value;
        i = skip(j, value);
    }
    return -1;
}
static void str(const Json *j, int i, char *out, size_t cap) {
    size_t n = 0;
    if (!cap)
        return;
    if (i >= 0 && j->t[i].type == JSMN_STRING) {
        for (int k = j->t[i].start; k < j->t[i].end && n + 1 < cap; ++k) {
            unsigned char c = (unsigned char)j->s[k];
            if (c == '\\' && k + 1 < j->t[i].end) {
                c = (unsigned char)j->s[++k];
                if (c == 'u') {
                    k += 4;
                    c = '?';
                } else if (c == 'n' || c == 'r' || c == 't')
                    c = ' ';
            }
            out[n++] = c >= 32 && c < 127 ? (char)c : '?';
        }
    }
    out[n] = 0;
}
static int number(const Json *j, int obj, const char *key, int fallback) {
    int i = field(j, obj, key);
    if (i < 0 || j->t[i].type != JSMN_PRIMITIVE || eq(j, i, "null"))
        return fallback;
    return atoi(j->s + j->t[i].start);
}
int json_string(const char *s, const char *key, char *out, size_t cap) {
    Json j;
    if (!parse(&j, s, strlen(s)))
        return 0;
    int i = field(&j, 0, key);
    str(&j, i, out, cap);
    return i >= 0;
}
int json_error(const char *s, char *out, size_t cap) {
    return json_string(s, "error", out, cap);
}

static int player(const Json *j, const char *key, char *out) {
    int obj = field(j, 0, key), n = field(j, obj, "name");
    int ai = number(j, obj, "aiLevel", 0);
    str(j, n, out, 32);
    if (!out[0])
        snprintf(out, 32, ai ? "Lichess AI %d" : "Opponent", ai);
    return number(j, obj, "rating", 0);
}
int position_event(Position *p, const char *s, size_t len) {
    Json j;
    if (!parse(&j, s, len))
        return -1;
    if (eq(&j, field(&j, 0, "type"), "opponentGone")) {
        p->opponent_gone = eq(&j, field(&j, 0, "gone"), "true");
        p->claim_seconds = p->opponent_gone ? number(&j, 0, "claimWinInSeconds", -1) : -1;
        return PRESENCE_UPDATED;
    }
    int full = eq(&j, field(&j, 0, "type"), "gameFull");
    if (!full && !eq(&j, field(&j, 0, "type"), "gameState"))
        return 0;
    Position next = *p;
    if (full) {
        int variant = field(&j, 0, "variant");
        int key = field(&j, variant, "key");
        if (key >= 0 && !eq(&j, key, "standard") && !eq(&j, key, "fromPosition"))
            return -2;
        str(&j, field(&j, 0, "initialFen"), next.initial, sizeof(next.initial));
        if (!next.initial[0])
            strcpy(next.initial, "startpos");
        next.white_rating = player(&j, "white", next.white);
        next.black_rating = player(&j, "black", next.black);
        next.ai = number(&j, field(&j, 0, "black"), "aiLevel", 0) ||
                  number(&j, field(&j, 0, "white"), "aiLevel", 0);
        next.rated = eq(&j, field(&j, 0, "rated"), "true");
        int clock = field(&j, 0, "clock");
        next.initial_ms = number(&j, clock, "initial", 0);
        next.increment_ms = number(&j, clock, "increment", 0);
    }
    int state = full ? field(&j, 0, "state") : 0;
    int moves = field(&j, state, "moves");
    if (moves < 0 || j.t[moves].type != JSMN_STRING || !next.initial[0] ||
        !position_fen(&next, next.initial))
        return -1;
    for (int i = j.t[moves].start; i < j.t[moves].end;) {
        while (i < j.t[moves].end && s[i] == ' ')
            ++i;
        if (i == j.t[moves].end)
            break;
        char move[6];
        int n = 0;
        while (i < j.t[moves].end && s[i] != ' ') {
            if (n == 5)
                return -1;
            move[n++] = s[i++];
        }
        move[n] = 0;
        if (!position_move(&next, move))
            return -1;
    }
    str(&j, field(&j, state, "status"), next.status, sizeof(next.status));
    if (!next.status[0])
        return -1;
    strcpy(next.reason, next.status);
    next.wtime = number(&j, state, "wtime", -1);
    next.btime = number(&j, state, "btime", -1);
    int expiration = field(&j, state, "expiration");
    next.expiration_ms =
        number(&j, expiration, "millisToMove", 0) - number(&j, expiration, "idleMillis", 0);
    next.ended = strcmp(next.status, "started") && strcmp(next.status, "created");
    if (!full && !next.ended && next.ply == p->ply) {
        next.opponent_gone = p->opponent_gone;
        next.claim_seconds = p->claim_seconds;
    }
    if (next.ended) {
        char winner[12];
        str(&j, field(&j, state, "winner"), winner, sizeof(winner));
        if (!strcmp(winner, "white") || !strcmp(winner, "black")) {
            next.winner = winner[0];
            snprintf(next.status, sizeof(next.status), "%s wins", winner);
        }
    } else if (eq(&j, field(&j, state, "wdraw"), "true"))
        next.draw_offer = 'w';
    else if (eq(&j, field(&j, state, "bdraw"), "true"))
        next.draw_offer = 'b';
    *p = next;
    return GAME_UPDATED;
}
static int read_game(const Json *j, int obj, Game *game) {
    int key = field(j, field(j, obj, "variant"), "key");
    if ((key >= 0 && !eq(j, key, "standard") && !eq(j, key, "fromPosition")) ||
        eq(j, field(j, field(j, obj, "compat"), "board"), "false"))
        return 0;
    Game next = {0};
    int id = field(j, obj, "gameId");
    if (id < 0)
        id = field(j, obj, "id");
    str(j, id, next.id, sizeof(next.id));
    if (strlen(next.id) != 8)
        return -1;
    for (int i = 0; i < 8; ++i)
        if (!isalnum((unsigned char)next.id[i]))
            return -1;
    int color = field(j, obj, "color");
    if (!eq(j, color, "white") && !eq(j, color, "black"))
        return -1;
    next.color = eq(j, color, "black") ? 'b' : 'w';
    next.my_turn = eq(j, field(j, obj, "isMyTurn"), "true");
    next.seconds_left = number(j, obj, "secondsLeft", -1);
    str(j, field(j, obj, "fen"), next.fen, sizeof(next.fen));
    str(j, field(j, obj, "lastMove"), next.last, sizeof(next.last));
    str(j, field(j, field(j, obj, "opponent"), "username"), next.opponent, sizeof(next.opponent));
    if (!next.opponent[0])
        strcpy(next.opponent, "Opponent");
    *game = next;
    return 1;
}
int parse_games(const char *s, Game *games, int cap) {
    Json j;
    if (!parse(&j, s, strlen(s)))
        return -1;
    int arr = field(&j, 0, "nowPlaying"), count = 0;
    if (arr < 0 || j.t[arr].type != JSMN_ARRAY)
        return -1;
    for (int i = arr + 1; i < j.n && j.t[i].start < j.t[arr].end && count < cap; i = skip(&j, i)) {
        int result = read_game(&j, i, &games[count]);
        if (result < 0)
            return -1;
        count += result;
    }
    return count;
}
int parse_game_start(const char *s, Game *game) {
    Json j;
    if (!parse(&j, s, strlen(s)))
        return -1;
    if (!eq(&j, field(&j, 0, "type"), "gameStart"))
        return 0;
    return read_game(&j, field(&j, 0, "game"), game);
}
