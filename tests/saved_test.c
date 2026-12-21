#include "saved.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define DIR_PATH "build/tests/saves"

static char *read_all(const char *path) {
    static char text[32768];
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t n = fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    text[n] = 0;
    return text;
}
static void play(Position *p, const char *fen, const char *const *moves) {
    memset(p, 0, sizeof(*p));
    assert(position_fen(p, fen));
    snprintf(p->initial, sizeof(p->initial), "%s", fen);
    for (; *moves; ++moves)
        assert(position_move(p, *moves));
}
static void clear_dir(void) {
    SavedInfo list[SAVED_MAX];
    int total, n;
    while ((n = saved_list(DIR_PATH, list, SAVED_MAX, &total)) > 0)
        for (int i = 0; i < n; ++i)
            assert(saved_delete(DIR_PATH, list[i].file));
    assert(total == 0);
}

int main(void) {
    mkdir("build", 0777);
    mkdir("build/tests", 0777);
    clear_dir();

    /* Fool's mate from the start: tags, SAN text and a full round trip. */
    Position game, loaded;
    const char *mate[] = {"f2f3", "e7e5", "g2g4", "d8h4", NULL};
    play(&game, "startpos", mate);
    game.ended = 1;
    game.winner = 'b';
    strcpy(game.reason, "mate");
    game.white_rating = 1500;
    assert(saved_write(DIR_PATH, "20261221-100000", "2026.12.21", &game, "Alice \"A\"", "Bob",
                       "https://lichess.org/abcdefgh"));
    char *text = read_all(DIR_PATH "/20261221-100000.pgn");
    assert(strstr(text, "[White \"Alice 'A'\"]\n"));
    assert(strstr(text, "[Result \"0-1\"]\n"));
    assert(strstr(text, "[WhiteElo \"1500\"]\n") && !strstr(text, "BlackElo"));
    assert(!strstr(text, "[FEN "));
    assert(strstr(text, "[PSPMoves \"f2f3 e7e5 g2g4 d8h4\"]\n"));
    assert(strstr(text, "\n1. f3 e5 2. g4 Qh4# 0-1\n"));

    SavedInfo info;
    assert(saved_load(DIR_PATH, "20261221-100000.pgn", &loaded, &info));
    assert(loaded.ply == 4 && loaded.ended && loaded.winner == 'b');
    assert(!strcmp(loaded.reason, "mate") && !strcmp(loaded.white, "Alice 'A'"));
    assert(!memcmp(loaded.board, game.board, 64) && !strcmp(loaded.moves[3], "d8h4"));
    assert(!strcmp(info.result, "0-1") && info.plies == 4 && !strcmp(info.date, "2026.12.21"));
    assert(loaded.white_rating == 1500 && !loaded.black_rating);
    Position frame;
    assert(position_review(&loaded, 2, &frame) && frame.board[21] == 'P' && frame.turn == 'w');

    /* Black to move from a custom FEN, with castling and a promotion. */
    const char *fen = "r3k3/1P6/8/8/8/8/8/4K2R b Kq - 0 30";
    const char *line[] = {"e8c8", "b7b8q", "c8d7", "e1g1", NULL};
    play(&game, fen, line);
    game.ended = 1;
    game.winner = 0;
    strcpy(game.reason, "draw");
    assert(saved_write(DIR_PATH, "20261221-120000", "2026.12.21", &game, NULL, "", NULL));
    text = read_all(DIR_PATH "/20261221-120000.pgn");
    assert(strstr(text, "[SetUp \"1\"]\n") && strstr(text, "[FEN \"r3k3/1P6/8/8/8/8/8/4K2R b Kq"));
    assert(strstr(text, "[White \"White\"]\n[Black \"Black\"]\n"));
    assert(strstr(text, "\n30... O-O-O 31. b8=Q+ Kd7 32. O-O 1/2-1/2\n"));
    assert(saved_load(DIR_PATH, "20261221-120000.pgn", &loaded, &info));
    assert(loaded.ply == 4 && !loaded.winner && !strcmp(info.result, "1/2-1/2"));
    assert(loaded.board[6] == 'K' && loaded.board[5] == 'R' && loaded.board[57] == 'Q');
    assert(position_review(&loaded, 1, &frame) && frame.board[58] == 'k');

    /* Unfinished or empty games are refused. */
    game.ended = 0;
    assert(!saved_write(DIR_PATH, "20261221-130000", "2026.12.21", &game, "a", "b", NULL));
    Position empty;
    const char *none[] = {NULL};
    play(&empty, "startpos", none);
    empty.ended = 1;
    assert(!saved_write(DIR_PATH, "20261221-130000", "2026.12.21", &empty, "a", "b", NULL));

    /* The list skips files it cannot replay and puts the newest first. */
    FILE *bad = fopen(DIR_PATH "/20261221-140000.pgn", "wb");
    fputs("[Event \"x\"]\n[PSPMoves \"e3e4\"]\n", bad);
    fclose(bad);
    bad = fopen(DIR_PATH "/notes.txt", "wb");
    fputs("not a game", bad);
    fclose(bad);
    SavedInfo list[SAVED_MAX];
    int total;
    assert(saved_list(DIR_PATH, list, SAVED_MAX, &total) == 2 && total == 3);
    assert(!strcmp(list[0].file, "20261221-120000.pgn") &&
           !strcmp(list[1].file, "20261221-100000.pgn"));
    assert(saved_list(DIR_PATH, list, 1, &total) == 1 && total == 3 &&
           !strcmp(list[0].file, "20261221-120000.pgn"));
    remove(DIR_PATH "/20261221-140000.pgn");
    remove(DIR_PATH "/notes.txt");

    /* Many saves: only the newest SAVED_MAX are opened and listed. */
    for (int i = 0; i < SAVED_MAX + 30; ++i) {
        char stamp[32];
        snprintf(stamp, sizeof(stamp), "20270101-%06d", i);
        assert(saved_write(DIR_PATH, stamp, "2027.01.01", &loaded, "a", "b", NULL));
    }
    assert(saved_list(DIR_PATH, list, SAVED_MAX, &total) == SAVED_MAX);
    assert(total == SAVED_MAX + 30 + 2);
    snprintf(info.file, sizeof(info.file), "20270101-%06d.pgn", SAVED_MAX + 29);
    assert(!strcmp(list[0].file, info.file));
    snprintf(info.file, sizeof(info.file), "20270101-%06d.pgn", 30);
    assert(!strcmp(list[SAVED_MAX - 1].file, info.file));
    /* An unreadable newest file is skipped and the next name fills its place. */
    bad = fopen(DIR_PATH "/20991231-000000.pgn", "wb");
    fputs("broken", bad);
    fclose(bad);
    assert(saved_list(DIR_PATH, list, SAVED_MAX, &total) == SAVED_MAX);
    assert(total == SAVED_MAX + 33 && strcmp(list[0].file, "20991231-000000.pgn"));
    remove(DIR_PATH "/20991231-000000.pgn");

    /* A file edited on Windows keeps working. */
    const char *crlf = "\xef\xbb\xbf[White \"W\"]\r\n[Result \"1-0\"]\r\n"
                       "[PSPMoves \"e2e4 e7e5\"]\r\n\r\n1. e4 e5 1-0\r\n";
    assert(saved_parse(crlf, &loaded, &info) && loaded.ply == 2 && loaded.winner == 'w');
    assert(!strcmp(info.white, "W"));
    clear_dir();
    puts("Saved-game checks passed: PGN tags and SAN, custom FEN, round trip, list order, bad "
         "files, many saves.");
    return 0;
}
