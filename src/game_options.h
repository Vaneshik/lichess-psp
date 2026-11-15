#ifndef GAME_OPTIONS_H
#define GAME_OPTIONS_H
#include <stddef.h>
enum { OPPONENT_HUMAN, OPPONENT_AI };
typedef struct {
    int opponent, clock, rated, level, color;
} GameOptions;
typedef struct {
    const char *label;
    int minutes, increment;
} ClockPreset;
#define CLOCK_PRESET_COUNT 4
extern const ClockPreset clock_presets[CLOCK_PRESET_COUNT];
extern const char *const color_names[3];
int game_form(const GameOptions *options, char *out, size_t cap);
#endif
