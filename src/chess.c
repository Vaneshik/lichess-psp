#include "core.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { WK = 1, WQ = 2, BK = 4, BQ = 8 };

static char color(char piece) {
    return piece == '.' ? 0 : isupper((unsigned char)piece) ? 'w' : 'b';
}
static int square(const char *s) {
    return s[0] >= 'a' && s[0] <= 'h' && s[1] >= '1' && s[1] <= '8' ? (s[1] - '1') * 8 + s[0] - 'a'
                                                                    : -1;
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
    char rights[5] = "-", target[3] = "-";
    p->turn = 'w';
    p->halfmove = 0;
    p->fullmove = 1;
    sscanf(fen, " %c %4s %2s %6d %6d", &p->turn, rights, target, &p->halfmove, &p->fullmove);
    if ((p->turn != 'w' && p->turn != 'b') || p->fullmove <= 0 || p->halfmove < 0)
        return 0;
    p->castles = (strchr(rights, 'K') ? WK : 0) | (strchr(rights, 'Q') ? WQ : 0) |
                 (strchr(rights, 'k') ? BK : 0) | (strchr(rights, 'q') ? BQ : 0);
    p->ep = square(target);
    p->ply = 0;
    p->last[0] = 0;
    p->valid = 1;
    p->ended = 0;
    p->winner = p->draw_offer = 0;
    p->reason[0] = 0;
    p->opponent_gone = 0;
    p->claim_seconds = -1;
    return 1;
}
static int rook_right(int sq) {
    switch (sq) {
    case 0:
        return WQ;
    case 7:
        return WK;
    case 56:
        return BQ;
    case 63:
        return BK;
    default:
        return 0;
    }
}
/* Both local play and server replay use the same board update. The stream is
 * authoritative, so only locally selected moves go through position_targets. */
static void apply(Position *p, int from, int to, char promotion) {
    char piece = p->board[from];
    int pawn = piece == 'P' || piece == 'p';
    p->halfmove = pawn || p->board[to] != '.' ? 0 : p->halfmove + 1;
    if (pawn && to == p->ep && p->board[to] == '.' && from % 8 != to % 8)
        p->board[from / 8 * 8 + to % 8] = '.';
    p->ep = pawn && abs(from - to) == 16 ? (from + to) / 2 : -1;
    p->castles &= ~(rook_right(from) | rook_right(to));
    if (piece == 'K' || piece == 'k') {
        p->castles &= piece == 'K' ? ~(WK | WQ) : ~(BK | BQ);
        if (abs(from - to) == 2 && from % 8 == 4) {
            int rook = to > from ? from + 3 : from - 4;
            p->board[(from + to) / 2] = p->board[rook];
            p->board[rook] = '.';
        }
    }
    if (promotion)
        piece = p->turn == 'w' ? (char)toupper((unsigned char)promotion) : promotion;
    p->board[to] = piece;
    p->board[from] = '.';
    p->fullmove += p->turn == 'b';
    p->turn = p->turn == 'w' ? 'b' : 'w';
    ++p->ply;
}
int position_move(Position *p, const char *move) {
    size_t len = strlen(move);
    if (len != 4 && len != 5)
        return 0;
    int a = square(move), b = square(move + 2);
    if (a < 0 || b < 0 || a == b || color(p->board[a]) != p->turn)
        return 0;
    char piece = p->board[a];
    int promotion = (piece == 'P' && b >= 56) || (piece == 'p' && b < 8);
    if (promotion != (len == 5) || (promotion && !strchr("qrbn", move[4])))
        return 0;
    /* Board API snapshots also use king-to-rook notation for standard castling. */
    if ((a == 4 || a == 60) && (piece == 'K' || piece == 'k') && (b == a + 3 || b == a - 4) &&
        p->board[b] == (piece == 'K' ? 'R' : 'r'))
        b = a + (b > a ? 2 : -2);
    if (color(p->board[b]) == p->turn)
        return 0;
    apply(p, a, b, move[4]);
    memcpy(p->last, move, len + 1);
    p->last[2] = (char)('a' + b % 8);
    if (p->ply <= REVIEW_PLIES)
        memcpy(p->moves[p->ply - 1], p->last, len + 1);
    return 1;
}

int position_review(const Position *game, int ply, Position *frame) {
    if (!game->ended || ply < 0 || ply > game->ply || game->ply > REVIEW_PLIES)
        return 0;
    if (!position_fen(frame, game->initial[0] ? game->initial : "startpos"))
        return 0;
    for (int i = 0; i < ply; ++i)
        if (!position_move(frame, game->moves[i]))
            return 0;
    return 1;
}

static int attacks(const Position *p, int from, int to) {
    int dx = to % 8 - from % 8, dy = to / 8 - from / 8;
    if (!dx && !dy)
        return 0;
    switch (p->board[from]) {
    case 'P':
        return abs(dx) == 1 && dy == 1;
    case 'p':
        return abs(dx) == 1 && dy == -1;
    case 'n':
    case 'N':
        return abs(dx * dy) == 2;
    case 'k':
    case 'K':
        return abs(dx) <= 1 && abs(dy) <= 1;
    case 'r':
    case 'R':
        if (dx && dy)
            return 0;
        break;
    case 'b':
    case 'B':
        if (abs(dx) != abs(dy))
            return 0;
        break;
    case 'q':
    case 'Q':
        if (dx && dy && abs(dx) != abs(dy))
            return 0;
        break;
    default:
        return 0;
    }
    int step = (dx > 0) - (dx < 0) + 8 * ((dy > 0) - (dy < 0));
    for (int i = from + step; i != to; i += step)
        if (p->board[i] != '.')
            return 0;
    return 1;
}
static int attacked(const Position *p, int square, char side) {
    for (int i = 0; i < 64; ++i)
        if (p->board[i] != '.' && color(p->board[i]) != side && attacks(p, i, square))
            return 1;
    return 0;
}
int position_check(const Position *p, char side) {
    const char *king = memchr(p->board, side == 'w' ? 'K' : 'k', 64);
    return king && attacked(p, (int)(king - p->board), side);
}
static int reaches(const Position *p, int from, int to) {
    char piece = p->board[from], dest = p->board[to];
    if (color(dest) == p->turn || dest == 'K' || dest == 'k')
        return 0;
    if (piece == 'P' || piece == 'p') {
        int step = piece == 'P' ? 8 : -8;
        if (attacks(p, from, to))
            return dest != '.' || (to == p->ep && p->board[to - step] == (step > 0 ? 'p' : 'P'));
        if (dest != '.')
            return 0;
        return to == from + step || (from / 8 == (step > 0 ? 1 : 6) && to == from + 2 * step &&
                                     p->board[from + step] == '.');
    }
    if ((piece == 'K' || piece == 'k') && from == (piece == 'K' ? 4 : 60) && abs(to - from) == 2) {
        int step = to > from ? 1 : -1, rook = step > 0 ? from + 3 : from - 4;
        return (p->castles & rook_right(rook)) && p->board[rook] == (piece == 'K' ? 'R' : 'r') &&
               p->board[from + step] == '.' && dest == '.' &&
               (step > 0 || p->board[from - 3] == '.') && !attacked(p, from, p->turn) &&
               !attacked(p, from + step, p->turn);
    }
    return attacks(p, from, to);
}
static int legal(const Position *p, int from, int to) {
    if (!reaches(p, from, to))
        return 0;
    Position after = *p;
    apply(&after, from, to, 0);
    return !position_check(&after, p->turn);
}
uint64_t position_targets(const Position *p, int from) {
    uint64_t targets = 0;
    if (!p->valid || p->ended || from < 0 || from >= 64 || color(p->board[from]) != p->turn)
        return 0;
    for (int to = 0; to < 64; ++to)
        if (legal(p, from, to))
            targets |= UINT64_C(1) << to;
    return targets;
}

/* Format only the visible plies. UCI remains the wire and replay format. */
int position_notation(const Position *game, int first, int count, MoveText *moves) {
    Position p = {0};
    if (first < 0 || count < 0 || first > game->ply - count || first > REVIEW_PLIES - count ||
        !position_fen(&p, game->initial[0] ? game->initial : "startpos"))
        return 0;
    for (int i = 0; i < first; ++i)
        if (!position_move(&p, game->moves[i]))
            return 0;
    for (int i = first; i < first + count; ++i) {
        const char *move = game->moves[i];
        char *out = moves[i - first];
        int from = square(move), to = square(move + 2);
        if (from < 0 || to < 0)
            return 0;
        char kind = toupper((unsigned char)p.board[from]);
        if (kind == 'K' && abs(to - from) == 2) {
            strcpy(out, to > from ? "O-O" : "O-O-O");
            out += strlen(out);
        } else {
            if (kind != 'P') {
                *out++ = kind;
                int ambiguous = 0, same_file = 0, same_rank = 0;
                for (int j = 0; j < 64; ++j) {
                    if (j == from || p.board[j] != p.board[from] || !legal(&p, j, to))
                        continue;
                    ambiguous = 1;
                    same_file |= j % 8 == from % 8;
                    same_rank |= j / 8 == from / 8;
                }
                if (ambiguous && (!same_file || same_rank))
                    *out++ = move[0];
                if (same_file)
                    *out++ = move[1];
            } else if (from % 8 != to % 8)
                *out++ = move[0];
            if (p.board[to] != '.' || (kind == 'P' && to == p.ep))
                *out++ = 'x';
            *out++ = move[2];
            *out++ = move[3];
            if (move[4]) {
                *out++ = '=';
                *out++ = toupper((unsigned char)move[4]);
            }
        }
        if (!position_move(&p, move))
            return 0;
        if (i + 1 == game->ply && !strcmp(game->reason, "mate"))
            *out++ = '#';
        else if (position_check(&p, p.turn))
            *out++ = '+';
        *out = 0;
    }
    return 1;
}

static int insufficient(const Position *p) {
    int knights = 0, bishops = 0;
    for (int i = 0; i < 64; ++i) {
        switch (p->board[i]) {
        case 'p':
        case 'P':
        case 'q':
        case 'Q':
        case 'r':
        case 'R':
            return 0;
        case 'b':
        case 'B':
            bishops |= 1 << ((i / 8 + i % 8) % 2);
            break;
        case 'n':
        case 'N':
            ++knights;
            break;
        }
    }
    return bishops ? bishops != 3 && !knights : knights <= 1;
}
static int repeated(LocalGame *game) {
    const Position *p = &game->pos;
    unsigned char *key = game->history[p->halfmove];
    memcpy(key, p->board, 64);
    key[64] = p->turn;
    key[65] = p->castles;
    key[66] = 0;
    /* En passant distinguishes repetitions only when a legal capture exists. */
    if (p->ep >= 0)
        for (int i = 0; i < 64; ++i)
            if ((p->board[i] == 'P' || p->board[i] == 'p') &&
                (position_targets(p, i) & (UINT64_C(1) << p->ep))) {
                key[66] = p->ep;
                break;
            }
    int count = 1;
    for (int i = p->halfmove - 2; i >= 0; i -= 2)
        if (!memcmp(game->history[i], key, sizeof(game->history[i])) && ++count == 3)
            return 1;
    return 0;
}
void local_start(LocalGame *game) {
    memset(game, 0, sizeof(*game));
    Position *p = &game->pos;
    position_fen(p, "startpos");
    p->wtime = p->btime = -1;
    strcpy(p->white, "White");
    strcpy(p->black, "Black");
    repeated(game);
}
int local_play(LocalGame *game, const char *move) {
    Position *p = &game->pos;
    if (strlen(move) < 4)
        return 0;
    int from = square(move), to = square(move + 2);
    if (to < 0 || !(position_targets(p, from) & (UINT64_C(1) << to)) || !position_move(p, move))
        return 0;
    int can_play = 0;
    for (int i = 0; i < 64 && !can_play; ++i)
        can_play = position_targets(p, i) != 0;
    if (!can_play) {
        if (position_check(p, p->turn)) {
            p->winner = p->turn == 'w' ? 'b' : 'w';
            strcpy(p->reason, "mate");
        } else
            strcpy(p->reason, "stalemate");
    } else if (insufficient(p))
        strcpy(p->reason, "insufficientMaterial");
    else if (p->halfmove >= 100)
        strcpy(p->reason, "fiftyMoves");
    else if (repeated(game))
        strcpy(p->reason, "repetition");
    p->ended = !!p->reason[0];
    return 1;
}
