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

int position_fen(Position *p, const char *fen) {
    if (!strcmp(fen, "startpos"))
        fen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    int rank = 7, file = 0;
    memset(p->board, '.', 64);
    while (*fen && *fen != ' ') {
        char c = *fen++;
        if (c == '/') {
            if (file != 8 || rank == 0)
                return 0;
            --rank;
            file = 0;
        } else if (c >= '1' && c <= '8') {
            file += c - '0';
            if (file > 8)
                return 0;
        } else {
            if (!strchr("prnbqkPRNBQK", c) || file >= 8)
                return 0;
            p->board[rank * 8 + file++] = c;
        }
    }
    if (rank != 0 || file != 8)
        return 0;
    p->turn = *fen == ' ' && fen[1] == 'b' ? 'b' : 'w';
    p->ply = 0;
    p->last[0] = 0;
    p->valid = 1;
    return 1;
}
static int square(const char *s) {
    return s[0] >= 'a' && s[0] <= 'h' && s[1] >= '1' && s[1] <= '8' ? (s[1] - '1') * 8 + s[0] - 'a'
                                                                    : -1;
}
int position_move(Position *p, const char *move) {
    size_t len = strlen(move);
    if (len != 4 && len != 5)
        return 0;
    int a = square(move), b = square(move + 2);
    if (a < 0 || b < 0 || a == b || p->board[a] == '.')
        return 0;
    char piece = p->board[a];
    if ((isupper((unsigned char)piece) ? 'w' : 'b') != p->turn)
        return 0;
    if (len == 5 && (tolower((unsigned char)piece) != 'p' || !strchr("qrbn", move[4])))
        return 0;
    if (tolower((unsigned char)piece) == 'p' && a % 8 != b % 8 && p->board[b] == '.') {
        int captured = b + (isupper((unsigned char)piece) ? -8 : 8);
        if (captured < 0 || captured >= 64)
            return 0;
        p->board[captured] = '.'; /* en passant */
    }
    if (tolower((unsigned char)piece) == 'k' && abs(a - b) == 2) {
        int rook_from = b > a ? a + 3 : a - 4, rook_to = b > a ? a + 1 : a - 1;
        if (rook_from < 0 || rook_from >= 64)
            return 0;
        p->board[rook_to] = p->board[rook_from];
        p->board[rook_from] = '.';
    }
    p->board[b] =
        len == 5 ? (isupper((unsigned char)piece) ? (char)toupper(move[4]) : move[4]) : piece;
    p->board[a] = '.';
    p->turn = p->turn == 'w' ? 'b' : 'w';
    ++p->ply;
    snprintf(p->last, sizeof(p->last), "%s", move);
    return 1;
}
static void player(const Json *j, const char *key, char *out) {
    int obj = field(j, 0, key), n = field(j, obj, "name");
    if (n >= 0)
        str(j, n, out, 32);
    else {
        int ai = number(j, obj, "aiLevel", 0);
        snprintf(out, 32, ai ? "Lichess AI %d" : "Opponent", ai);
    }
}
int position_event(Position *p, const char *s, size_t len) {
    Json j;
    if (!parse(&j, s, len))
        return -1;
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
        player(&j, "white", next.white);
        player(&j, "black", next.black);
    }
    int state = full ? field(&j, 0, "state") : 0;
    int moves = field(&j, state, "moves");
    if (moves < 0 || !next.initial[0] || !position_fen(&next, next.initial))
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
    next.wtime = number(&j, state, "wtime", -1);
    next.btime = number(&j, state, "btime", -1);
    next.ended = strcmp(next.status, "started") && strcmp(next.status, "created");
    if (next.ended) {
        char winner[12];
        str(&j, field(&j, state, "winner"), winner, sizeof(winner));
        if (winner[0])
            snprintf(next.status, sizeof(next.status), "%s wins", winner);
    }
    *p = next;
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
        int variant = field(&j, i, "variant"), key = field(&j, variant, "key");
        if (key >= 0 && !eq(&j, key, "standard") && !eq(&j, key, "fromPosition"))
            continue;
        Game *g = &games[count];
        memset(g, 0, sizeof(*g));
        str(&j, field(&j, i, "gameId"), g->id, sizeof(g->id));
        char color[8];
        str(&j, field(&j, i, "color"), color, sizeof(color));
        g->color = !strcmp(color, "black") ? 'b' : 'w';
        str(&j, field(&j, field(&j, i, "opponent"), "username"), g->opponent, sizeof(g->opponent));
        if (g->id[0])
            ++count;
    }
    return count;
}
int parse_game_start(const char *s, Game *game) {
    Json j;
    if (!parse(&j, s, strlen(s)))
        return -1;
    if (!eq(&j, field(&j, 0, "type"), "gameStart"))
        return 0;
    int obj = field(&j, 0, "game"), variant = field(&j, obj, "variant");
    int key = field(&j, variant, "key");
    if (key >= 0 && !eq(&j, key, "standard") && !eq(&j, key, "fromPosition"))
        return 0;
    Game next;
    memset(&next, 0, sizeof(next));
    int id = field(&j, obj, "gameId");
    if (id < 0)
        id = field(&j, obj, "id");
    str(&j, id, next.id, sizeof(next.id));
    if (strlen(next.id) != 8)
        return -1;
    for (int i = 0; i < 8; ++i)
        if (!isalnum((unsigned char)next.id[i]))
            return -1;
    int color = field(&j, obj, "color");
    if (!eq(&j, color, "white") && !eq(&j, color, "black"))
        return -1;
    next.color = eq(&j, color, "black") ? 'b' : 'w';
    str(&j, field(&j, field(&j, obj, "opponent"), "username"), next.opponent,
        sizeof(next.opponent));
    if (!next.opponent[0])
        strcpy(next.opponent, "Opponent");
    *game = next;
    return 1;
}
