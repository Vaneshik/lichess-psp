#include "core.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void replay(Position *p, const char *moves) {
    char json[2048];
    snprintf(json, sizeof(json),
             "{\"type\":\"gameState\",\"moves\":\"%s\",\"wtime\":123000,\"btime\":456000,"
             "\"status\":\"started\"}",
             moves);
    assert(position_event(p, json, strlen(json)) == 1);
}
int main(void) {
    Position p = {0};
    const char *full =
        "{\"type\":\"gameFull\",\"variant\":{\"key\":\"standard\"},\"initialFen\":\"startpos\","
        "\"white\":{\"name\":\"alice\"},\"black\":{\"aiLevel\":1},\"state\":{\"moves\":\"e2e4 "
        "e7e5\",\"status\":\"started\",\"wtime\":600000,\"btime\":600000}}";
    assert(position_event(&p, full, strlen(full)) == 1);
    assert(p.ply == 2 && p.turn == 'w' && p.board[28] == 'P' && p.board[36] == 'p');
    assert(!strcmp(p.white, "alice") && !strcmp(p.black, "Lichess AI 1"));
    replay(&p, "e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1 f8e7 f1e1 b7b5 a4b3 d7d6 c2c3 e8g8");
    assert(p.board[6] == 'K' && p.board[4] == 'R' && p.board[7] == '.');
    assert(p.board[62] == 'k' && p.board[61] == 'r' && p.board[63] == '.');
    assert(p.wtime == 123000 && p.btime == 456000 && p.ply == 16);
    /* Repeated and shorter snapshots replace state; never duplicate moves. */
    replay(&p, "e2e4 e7e5");
    assert(p.ply == 2 && p.board[4] == 'K' && p.board[7] == 'R');
    replay(&p, "e2e4 a7a6 e4e5 d7d5 e5d6");
    assert(p.board[43] == 'P' && p.board[35] == '.' && p.board[36] == '.');
    strcpy(p.initial, "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
    replay(&p, "e1c1 e8c8");
    assert(p.board[2] == 'K' && p.board[3] == 'R' && p.board[0] == '.');
    assert(p.board[58] == 'k' && p.board[59] == 'r');
    strcpy(p.initial, "7k/P7/8/8/8/8/7p/K7 w - - 0 1");
    replay(&p, "a7a8n h2h1q");
    assert(p.board[56] == 'N' && p.board[7] == 'q');
    Position before = p;
    const char *bad = "{\"type\":\"gameState\",\"moves\":\"z9a0\",\"status\":\"started\"}";
    assert(position_event(&p, bad, strlen(bad)) == -1);
    assert(!memcmp(&p, &before, sizeof(p)));
    assert(position_event(&p, "{", 1) == -1);
    const char *chat = "{\"type\":\"chatLine\",\"text\":\"abc\"}";
    assert(position_event(&p, chat, strlen(chat)) == 0);
    assert(!memcmp(&p, &before, sizeof(p)));
    const char *end = "{\"type\":\"gameState\",\"moves\":\"a7a8n "
                      "h2h1q\",\"status\":\"resign\",\"winner\":\"white\"}";
    assert(position_event(&p, end, strlen(end)) == 1 && p.ended && !strcmp(p.status, "white wins"));
    assert(p.wtime == -1 && p.btime == -1);
    Game games[4];
    const char *list =
        "{\"nowPlaying\":[{\"gameId\":\"abcdefgh\",\"variant\":{\"key\":\"standard\"},\"opponent\":"
        "{\"username\":\"bob\"},\"color\":\"black\"},{\"gameId\":\"skipthis\",\"variant\":{\"key\":"
        "\"chess960\"}},{\"gameId\":\"ijklmnop\",\"variant\":{\"key\":\"fromPosition\"},"
        "\"opponent\":{\"username\":\"carol\"},\"color\":\"white\"}]}";
    assert(parse_games(list, games, 4) == 2 && games[0].color == 'b' &&
           !strcmp(games[1].opponent, "carol"));
    assert(parse_games(list, games, 1) == 1);
    assert(parse_games("{\"nowPlaying\":[]}", games, 4) == 0);
    assert(parse_games("{\"error\":\"bad\"}", games, 4) == -1);
    char error[32];
    assert(json_error("{\"error\":\"Illegal move\"}", error, sizeof(error)) &&
           !strcmp(error, "Illegal move"));
    assert(!position_fen(&p, "9/8/8/8/8/8/8/8 w"));
    assert(!position_fen(&p, "8/8 w"));
    puts("All core checks passed: stream snapshots, special moves, errors, game lists.");
    return 0;
}
