#include "saved.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* Largest file: 1024 plies of SAN (~9 KB) plus the same moves in UCI (~6 KB). */
static char text_buffer[24 * 1024];
static Position scratch;

static const char *result_of(const Position *p) {
    if (p->winner == 'w')
        return "1-0";
    if (p->winner == 'b')
        return "0-1";
    if (!strcmp(p->reason, "aborted") || !strcmp(p->reason, "noStart") ||
        !strcmp(p->reason, "unknownFinish") || !p->ended)
        return "*";
    return "1/2-1/2";
}
static void tag(FILE *f, const char *name, const char *value) {
    fprintf(f, "[%s \"", name);
    for (; *value; ++value)
        fputc(*value == '"' ? '\'' : *value == '\\' ? '/' : *value, f);
    fputs("\"]\n", f);
}
int saved_write(const char *dir, const char *stamp, const char *date, const Position *game,
                const char *white, const char *black, const char *site) {
    if (!game->ended || game->ply <= 0 || game->ply > REVIEW_PLIES)
        return 0;
    mkdir(dir, 0777);
    char path[96];
    snprintf(path, sizeof(path), "%s/%s.pgn", dir, stamp);
    FILE *f = fopen(path, "wb");
    if (!f)
        return 0;
    const char *result = result_of(game);
    int custom = game->initial[0] && strcmp(game->initial, "startpos") &&
                 strcmp(game->initial, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    tag(f, "Event", "Lichess PSP");
    tag(f, "Site", site && site[0] ? site : "PSP");
    tag(f, "Date", date);
    tag(f, "White", white && white[0] ? white : "White");
    tag(f, "Black", black && black[0] ? black : "Black");
    tag(f, "Result", result);
    if (game->white_rating) {
        char rating[12];
        snprintf(rating, sizeof(rating), "%d", game->white_rating);
        tag(f, "WhiteElo", rating);
    }
    if (game->black_rating) {
        char rating[12];
        snprintf(rating, sizeof(rating), "%d", game->black_rating);
        tag(f, "BlackElo", rating);
    }
    if (custom) {
        tag(f, "SetUp", "1");
        tag(f, "FEN", game->initial);
    }
    if (game->reason[0])
        tag(f, "Termination", game->reason);
    fputs("[PSPMoves \"", f);
    for (int i = 0; i < game->ply; ++i)
        fprintf(f, i ? " %s" : "%s", game->moves[i]);
    fputs("\"]\n\n", f);

    /* SAN for other programs. The first move number follows a custom FEN. */
    Position start = {0};
    if (!position_fen(&start, custom ? game->initial : "startpos")) {
        fclose(f);
        remove(path);
        return 0;
    }
    int number = start.fullmove, black_first = start.turn == 'b', column = 0;
    for (int first = 0; first < game->ply; first += 16) {
        int count = game->ply - first < 16 ? game->ply - first : 16;
        MoveText san[16];
        if (!position_notation(game, first, count, san)) {
            fclose(f);
            remove(path);
            return 0;
        }
        for (int i = 0; i < count; ++i) {
            int ply = first + i, white_move = (ply + black_first) % 2 == 0;
            char word[192];
            if (white_move)
                snprintf(word, sizeof(word), "%d. %s", number, san[i]);
            else if (ply == 0)
                snprintf(word, sizeof(word), "%d... %s", number, san[i]);
            else
                snprintf(word, sizeof(word), "%s", san[i]);
            if (!white_move)
                ++number;
            int len = (int)strlen(word);
            if (column && column + 1 + len > 79) {
                fputc('\n', f);
                column = 0;
            }
            fprintf(f, column ? " %s" : "%s", word);
            column += (column ? 1 : 0) + len;
        }
    }
    fprintf(f, column ? " %s\n" : "%s\n", result);
    return fclose(f) == 0;
}

/* Copies the quoted value of a "[Name "value"]" line. */
static int tag_value(const char *line, const char *name, char *out, size_t cap) {
    size_t n = strlen(name);
    if (line[0] != '[' || strncmp(line + 1, name, n) || line[1 + n] != ' ' || line[2 + n] != '"')
        return 0;
    const char *value = line + 3 + n;
    size_t len = 0;
    while (value[len] && value[len] != '"' && value[len] != '\n')
        ++len;
    if (value[len] != '"')
        return 0;
    if (len >= cap)
        len = cap - 1;
    memcpy(out, value, len);
    out[len] = 0;
    return 1;
}
int saved_parse(const char *text, Position *game, SavedInfo *info) {
    char fen[128] = "", termination[24] = "", result[8] = "*", value[32];
    const char *moves = NULL;
    memset(info->white, 0, sizeof(info->white));
    memset(info->black, 0, sizeof(info->black));
    info->date[0] = 0;
    int white_rating = 0, black_rating = 0;
    const char *line = text;
    if (!strncmp(line, "\xef\xbb\xbf", 3))
        line += 3;
    while (*line == '[') {
        if (tag_value(line, "White", info->white, sizeof(info->white)) ||
            tag_value(line, "Black", info->black, sizeof(info->black)) ||
            tag_value(line, "Date", info->date, sizeof(info->date)) ||
            tag_value(line, "Result", result, sizeof(result)) ||
            tag_value(line, "FEN", fen, sizeof(fen)) ||
            tag_value(line, "Termination", termination, sizeof(termination))) {
        } else if (tag_value(line, "WhiteElo", value, sizeof(value)))
            white_rating = atoi(value);
        else if (tag_value(line, "BlackElo", value, sizeof(value)))
            black_rating = atoi(value);
        else if (!strncmp(line, "[PSPMoves \"", 11))
            moves = line + 11;
        const char *next = strchr(line, '\n');
        if (!next)
            break;
        line = next + 1;
    }
    if (!moves)
        return 0;
    memset(game, 0, sizeof(*game));
    if (!position_fen(game, fen[0] ? fen : "startpos"))
        return 0;
    snprintf(game->initial, sizeof(game->initial), "%s", fen[0] ? fen : "startpos");
    while (*moves && *moves != '"') {
        char move[6];
        int len = 0;
        while (moves[len] && moves[len] != ' ' && moves[len] != '"')
            ++len;
        if (len < 4 || len > 5 || game->ply >= REVIEW_PLIES)
            return 0;
        memcpy(move, moves, (size_t)len);
        move[len] = 0;
        if (!position_move(game, move))
            return 0;
        moves += len;
        while (*moves == ' ')
            ++moves;
    }
    if (*moves != '"' || game->ply == 0)
        return 0;
    game->ended = 1;
    game->winner = !strcmp(result, "1-0") ? 'w' : !strcmp(result, "0-1") ? 'b' : 0;
    snprintf(game->reason, sizeof(game->reason), "%s",
             termination[0] ? termination : !strcmp(result, "*") ? "aborted" : "");
    snprintf(game->status, sizeof(game->status), "%s", game->reason);
    snprintf(game->white, sizeof(game->white), "%s", info->white);
    snprintf(game->black, sizeof(game->black), "%s", info->black);
    game->white_rating = white_rating;
    game->black_rating = black_rating;
    snprintf(info->result, sizeof(info->result), "%s", result);
    info->plies = game->ply;
    return 1;
}
int saved_load(const char *dir, const char *file, Position *game, SavedInfo *info) {
    char path[96];
    snprintf(path, sizeof(path), "%s/%s", dir, file);
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    size_t n = fread(text_buffer, 1, sizeof(text_buffer) - 1, f);
    fclose(f);
    text_buffer[n] = 0;
    if (!saved_parse(text_buffer, game, info))
        return 0;
    snprintf(info->file, sizeof(info->file), "%s", file);
    return 1;
}
/* Opening a file on the memory stick costs 15-18 ms, so the list is chosen by
 * name first (the names are save times) and only the newest files are opened.
 * A few spare names stand in for files that turn out to be unreadable. */
#define SPARE_NAMES 16
static char names[SAVED_MAX + SPARE_NAMES][sizeof(((SavedInfo *)0)->file)];
int saved_list(const char *dir, SavedInfo *list, int cap, int *total) {
    *total = 0;
    if (cap > SAVED_MAX)
        cap = SAVED_MAX;
    DIR *d = opendir(dir);
    if (!d)
        return 0;
    int kept = 0, room = cap + SPARE_NAMES;
    struct dirent *entry;
    while ((entry = readdir(d))) {
        const char *name = entry->d_name;
        size_t len = strlen(name);
        if (len < 5 || len >= sizeof(names[0]) || strcmp(name + len - 4, ".pgn"))
            continue;
        ++*total;
        int at = kept;
        while (at > 0 && strcmp(names[at - 1], name) < 0)
            --at;
        if (at >= room)
            continue;
        int last = kept < room ? kept : room - 1;
        memmove(names[at + 1], names[at], (size_t)(last - at) * sizeof(names[0]));
        memcpy(names[at], name, len + 1);
        if (kept < room)
            ++kept;
    }
    closedir(d);
    int count = 0;
    for (int i = 0; i < kept && count < cap; ++i)
        if (saved_load(dir, names[i], &scratch, &list[count]))
            ++count;
    return count;
}
int saved_delete(const char *dir, const char *file) {
    char path[96];
    snprintf(path, sizeof(path), "%s/%s", dir, file);
    return remove(path) == 0;
}
