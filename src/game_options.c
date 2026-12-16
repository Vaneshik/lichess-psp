#include "game_options.h"
#include <stdio.h>
const ClockPreset clock_presets[CLOCK_PRESET_COUNT] = {
    {"10+0", 10, 0}, {"10+5", 10, 5}, {"15+10", 15, 10}, {"30+0", 30, 0}};
static const char *const color_names[3] = {"random", "white", "black"};
int game_form(const GameOptions *o, char *out, size_t cap) {
    if (!o || o->opponent < 0 || o->opponent > 1 || o->clock < 0 ||
        o->clock >= CLOCK_PRESET_COUNT || o->rated < 0 || o->rated > 1 || o->level < 1 ||
        o->level > 8 || o->color < 0 || o->color > 2)
        return 0;
    const ClockPreset *clock = &clock_presets[o->clock];
    int n;
    if (o->opponent == OPPONENT_AI)
        n = snprintf(out, cap,
                     "level=%d&clock.limit=%d&clock.increment=%d&color=%s&variant=standard",
                     o->level, clock->minutes * 60, clock->increment, color_names[o->color]);
    else
        n = snprintf(out, cap, "time=%d&increment=%d&rated=%s&color=%s&variant=standard",
                     clock->minutes, clock->increment, o->rated ? "true" : "false",
                     color_names[o->color]);
    return n >= 0 && (size_t)n < cap;
}
