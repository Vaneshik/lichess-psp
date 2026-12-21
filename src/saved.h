#ifndef LICHESS_SAVED_H
#define LICHESS_SAVED_H
#include "core.h"

/* Finished games kept on the memory stick as PGN files. The PSPMoves tag holds
 * the UCI moves, so loading never has to parse SAN; the SAN move text is for
 * other chess programs. */
#define SAVED_DIR "saves"
#define SAVED_MAX 48
typedef struct {
    char file[40]; /* name inside SAVED_DIR */
    char white[32], black[32], result[8], date[24];
    int plies;
} SavedInfo;

/* stamp names the file (e.g. "20261221-180412"); date is shown in the list. */
int saved_write(const char *dir, const char *stamp, const char *date, const Position *game,
                const char *white, const char *black, const char *site);
/* Fills list with the newest readable games, newest first, and returns how
 * many. Opens at most cap files plus a few spares for unreadable ones; total
 * gets the number of .pgn files in dir. */
int saved_list(const char *dir, SavedInfo *list, int cap, int *total);
int saved_load(const char *dir, const char *file, Position *game, SavedInfo *info);
int saved_parse(const char *text, Position *game, SavedInfo *info);
int saved_delete(const char *dir, const char *file);
#endif
