#include "core.h"
#include "game_options.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    char form[192];
    GameOptions options = {OPPONENT_HUMAN, 0, 0, 1, 0};
    assert(game_form(&options, form, sizeof(form)));
    assert(!strcmp(form, "time=10&increment=0&rated=false&color=random&variant=standard"));
    options.clock = 1;
    assert(game_form(&options, form, sizeof(form)));
    assert(!strcmp(form, "time=10&increment=5&rated=false&color=random&variant=standard"));
    options.rated = 1;
    options.color = 2;
    options.clock = 2;
    assert(game_form(&options, form, sizeof(form)));
    assert(!strcmp(form, "time=15&increment=10&rated=true&color=black&variant=standard"));
    options.opponent = OPPONENT_AI;
    options.level = 8;
    assert(game_form(&options, form, sizeof(form)));
    assert(
        !strcmp(form, "level=8&clock.limit=900&clock.increment=10&color=black&variant=standard"));
    assert(!strstr(form, "rated="));
    assert(!game_form(&options, form, 4));
    options.clock = 4;
    assert(!game_form(&options, form, sizeof(form)));
    options.clock = 0;
    options.level = 9;
    assert(!game_form(&options, form, sizeof(form)));
    options.level = 1;
    options.color = -1;
    assert(!game_form(&options, form, sizeof(form)));
    Game game = {0};
    const char *start =
        "{\"type\":\"gameStart\",\"game\":{\"gameId\":\"game0001\",\"color\":\"black\",\"variant\":"
        "{\"key\":\"standard\"},\"opponent\":{\"username\":\"Opponent\"}}}";
    assert(parse_game_start(start, &game) == 1 && !strcmp(game.id, "game0001") &&
           game.color == 'b');
    assert(!strcmp(game.opponent, "Opponent"));
    assert(parse_game_start("{\"type\":\"gameFinish\",\"game\":{\"id\":\"game0001\"}}", &game) ==
           0);
    assert(parse_game_start(
               "{\"type\":\"gameStart\",\"game\":{\"id\":\"game0002\",\"color\":\"white\"}}",
               &game) == 1 &&
           game.color == 'w');
    assert(parse_game_start(
               "{\"type\":\"gameStart\",\"game\":{\"id\":\"bad/path\",\"color\":\"white\"}}",
               &game) == -1);
    assert(parse_game_start(
               "{\"type\":\"gameStart\",\"game\":{\"id\":\"game0003\",\"color\":\"red\"}}",
               &game) == -1);
    assert(parse_game_start("{\"type\":\"gameStart\",\"game\":{\"id\":\"game0004\",\"color\":"
                            "\"white\",\"variant\":{\"key\":\"chess960\"}}}",
                            &game) == 0);
    puts("Lobby checks passed: seek/AI forms, controls, events, colors and malformed data.");
    return 0;
}
