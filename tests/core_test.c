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
static void check_local_game(void) {
    LocalGame game;
    local_start(&game);
    Position *p = &game.pos;
    assert(!local_play(&game, "e2e5") && !local_play(&game, "e7e5"));
    assert(p->ply == 0 && p->turn == 'w');
    assert(local_play(&game, "f2f3") && local_play(&game, "e7e5"));
    assert(local_play(&game, "g2g4") && local_play(&game, "d8h4"));
    assert(p->ended && p->winner == 'b' && !strcmp(p->reason, "mate"));
    MoveText moves[4];
    assert(position_notation(p, 0, 4, moves));
    assert(!strcmp(moves[0], "f3") && !strcmp(moves[3], "Qh4#"));
    assert(!local_play(&game, "a2a3"));
    Position frame = {0};
    assert(position_review(p, 3, &frame) && frame.board[59] == 'q' && frame.turn == 'b');
    assert(position_review(p, 4, &frame) && !memcmp(frame.board, p->board, 64));
    assert(position_review(p, 0, &frame) && frame.board[13] == 'P');
    assert(!position_review(p, 5, &frame) && p->ended && p->board[31] == 'q');
    local_start(&game);
    for (int i = 0; i < 2; ++i) {
        assert(local_play(&game, "g1f3") && local_play(&game, "g8f6"));
        assert(local_play(&game, "f3g1") && local_play(&game, "f6g8"));
        assert(p->ended == i);
    }
    assert(!p->winner && !strcmp(p->reason, "repetition"));

    local_start(&game);
    assert(position_fen(p, "7k/5K2/8/6Q1/8/8/8/8 w - - 0 42"));
    assert(local_play(&game, "g5g6") && !strcmp(p->reason, "stalemate"));
    local_start(&game);
    assert(position_fen(p, "7k/P7/8/8/8/8/8/K7 w - - 0 1"));
    assert(!local_play(&game, "a7a8") && local_play(&game, "a7a8n"));
    assert(p->board[56] == 'N' && p->ended && !strcmp(p->reason, "insufficientMaterial"));
    local_start(&game);
    assert(position_fen(p, "7k/8/8/8/8/8/8/K3R3 w - - 99 51"));
    assert(local_play(&game, "e1e3") && !strcmp(p->reason, "fiftyMoves"));
    /* The e-pawn is pinned. Removing both pawns would expose the king. */
    local_start(&game);
    assert(position_fen(p, "7k/8/8/r2pP2K/8/8/8/8 w - d6 0 2"));
    assert(!local_play(&game, "e5d6") && local_play(&game, "e5e6"));
    local_start(&game);
    assert(position_fen(p, "4kr2/8/8/8/8/8/8/R3K2R w KQ - 0 1"));
    assert(!local_play(&game, "e1g1") && local_play(&game, "e1c1"));
    assert(p->board[2] == 'K' && p->board[3] == 'R' && !p->castles);
}
int main(void) {
    check_local_game();
    Position p = {0};
    const char *full =
        "{\"type\":\"gameFull\",\"variant\":{\"key\":\"standard\"},\"initialFen\":\"startpos\","
        "\"white\":{\"name\":\"alice\"},\"black\":{\"aiLevel\":1},\"state\":{\"moves\":\"e2e4 "
        "e7e5\",\"status\":\"started\",\"wtime\":600000,\"btime\":600000}}";
    assert(position_event(&p, full, strlen(full)) == 1);
    assert(p.ply == 2 && p.turn == 'w' && p.board[28] == 'P' && p.board[36] == 'p');
    assert(!strcmp(p.white, "alice") && !strcmp(p.black, "Lichess AI 1"));
    const char *gone = "{\"type\":\"opponentGone\",\"gone\":true,\"claimWinInSeconds\":50}";
    assert(position_event(&p, gone, strlen(gone)) == PRESENCE_UPDATED);
    assert(p.opponent_gone && p.claim_seconds == 50 && p.ply == 2 && p.wtime == 600000);
    const char *back = "{\"type\":\"opponentGone\",\"gone\":false}";
    assert(position_event(&p, back, strlen(back)) == PRESENCE_UPDATED);
    assert(!p.opponent_gone && p.claim_seconds < 0);
    replay(&p, "e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1 f8e7 f1e1 b7b5 a4b3 d7d6 c2c3 e8g8");
    assert(p.board[6] == 'K' && p.board[4] == 'R' && p.board[7] == '.');
    assert(p.board[62] == 'k' && p.board[61] == 'r' && p.board[63] == '.');
    assert(p.wtime == 123000 && p.btime == 456000 && p.ply == 16);
    /* Repeated and shorter snapshots replace state; never duplicate moves. */
    replay(&p, "e2e4 e7e5");
    assert(p.ply == 2 && p.board[4] == 'K' && p.board[7] == 'R');
    replay(&p, "e2e4 a7a6 e4e5 d7d5 e5d6");
    assert(p.board[43] == 'P' && p.board[35] == '.' && p.board[36] == '.');
    MoveText moves[2];
    assert(position_notation(&p, 3, 2, moves) && !strcmp(moves[1], "exd6"));
    assert(!position_notation(&p, 4, 2, moves));
    strcpy(p.initial, "4r2k/8/8/8/8/8/4N1N1/4K3 w - - 0 1");
    replay(&p, "g2f4");
    assert(position_notation(&p, 0, 1, moves) && !strcmp(moves[0], "Nf4"));
    strcpy(p.initial, "7k/8/8/8/8/8/4N1N1/4K3 w - - 0 1");
    replay(&p, "g2f4");
    assert(position_notation(&p, 0, 1, moves) && !strcmp(moves[0], "Ngf4"));
    strcpy(p.initial, "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
    replay(&p, "e1c1 e8c8");
    assert(p.board[2] == 'K' && p.board[3] == 'R' && p.board[0] == '.');
    assert(p.board[58] == 'k' && p.board[59] == 'r');
    replay(&p, "e1h1 e8a8");
    assert(position_notation(&p, 0, 2, moves));
    assert(!strcmp(moves[0], "O-O") && !strcmp(moves[1], "O-O-O"));
    assert(p.board[6] == 'K' && p.board[5] == 'R' && p.board[7] == '.');
    assert(p.board[58] == 'k' && p.board[59] == 'r' && !strcmp(p.last, "e8c8"));
    const char *offer = "{\"type\":\"gameState\",\"moves\":\"e1h1 e8a8\","
                        "\"status\":\"started\",\"bdraw\":true}";
    assert(position_event(&p, offer, strlen(offer)) == 1 && p.draw_offer == 'b');
    replay(&p, "e1h1 e8a8");
    assert(!p.draw_offer);
    strcpy(p.initial, "7k/P7/8/8/8/8/7p/K7 w - - 0 1");
    replay(&p, "a7a8n h2h1q");
    assert(position_notation(&p, 0, 2, moves));
    assert(!strcmp(moves[0], "a8=N") && !strcmp(moves[1], "h1=Q+"));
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
    assert(p.winner == 'w' && !strcmp(p.reason, "resign"));
    Position frame = {0};
    assert(position_review(&p, 1, &frame) && frame.board[56] == 'N' && frame.board[15] == 'p');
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
    const char *compatible =
        "{\"nowPlaying\":[{\"gameId\":\"skipped1\",\"compat\":{\"board\":false}},"
        "{\"gameId\":\"ongoing1\",\"color\":\"black\",\"isMyTurn\":true,\"secondsLeft\":32,"
        "\"fen\":\"7k/P7/8/8/8/8/8/K7 b - - 0 1\",\"lastMove\":\"a6a7\"}]}";
    assert(parse_games(compatible, games, 4) == 1 && games[0].my_turn &&
           games[0].seconds_left == 32 && !strcmp(games[0].id, "ongoing1"));
    assert(!strcmp(games[0].last, "a6a7") && position_fen(&frame, games[0].fen));
    assert(frame.turn == 'b' && frame.board[48] == 'P');
    assert(parse_games("{\"nowPlaying\":[{\"gameId\":\"broken\"}]}", games, 4) == -1);
    char error[32];
    assert(json_error("{\"error\":\"Illegal move\"}", error, sizeof(error)) &&
           !strcmp(error, "Illegal move"));
    assert(!position_fen(&p, "9/8/8/8/8/8/8/8 w"));
    assert(!position_fen(&p, "8/8 w"));
    puts("All core checks passed: stream snapshots, special moves, errors, game lists.");
    return 0;
}
