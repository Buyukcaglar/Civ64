/*
 * civ64_game.h - civ64_game.c: runs the translated program (rt_WinStartupEntry with the game's
 * WinMain); returns only if the start-up entry returns, which host_exit normally prevents.
 */
#ifndef CIV64_GAME_H
#define CIV64_GAME_H

#include <stddef.h>

void civ64_run_game(void);

/* UNITS-64 (units.ini, docs/units-ini-record.md): the player's optional unit rules.
 * civ64_units_parse reads the file's bytes (UTF-8 or ASCII, any line ends) and keeps the units it
 * names; civ64_run_game then writes them into the game's unit table (g_unitTypes, 1420:1A38)
 * before the game's WinMain, so a new game uses them and a loaded save keeps the table it carries.
 * Returns the number of units changed; warn gets one line per problem (empty: none), name the
 * file's [Rules] Name (empty: none).  Nothing is changed by a file with no valid unit line. */
int civ64_units_parse(const char *text, size_t len, char *warn, size_t warn_n, char *name, size_t name_n);

#endif /* CIV64_GAME_H */
