/**
 * @file cheat_list.h
 * @brief The cheats of one game: NAME.cht next to it, which of them are on, and putting them to work
 * @ingroup menu
 */

#ifndef CHEAT_LIST_H__
#define CHEAT_LIST_H__

#include <stdbool.h>
#include <stdint.h>

#include "cheat_codes.h"

typedef struct {
    char *name;
    bool on;
    bool enabler;           /**< An N64 "must be on" code; the first is added by itself when none is on */
    int16_t datel;          /**< Line in NAME.datel (hand-made list), or -1 */
    uint32_t code_at;       /**< Where in NAME.cht the codes are */
    uint16_t code_length;
    uint8_t switch_length;
    uint32_t switch_at;     /**< Where in NAME.cht the on/off value is, 0 = nowhere */
} cheat_t;

typedef enum { CHEAT_START_NONE, CHEAT_START_WITH, CHEAT_START_WITHOUT } cheat_start_t;

/** Reads the cheats of a game, those that are on first. Returns how many there are. */
int cheat_list_load (const char *game, cheat_system_t system);
void cheat_list_free (void);
cheat_t *cheat_list (int *count);
int cheat_list_on_count (void);
/** Switches one cheat, and remembers it on the card. False if it could not be saved. */
bool cheat_list_switch (int index, bool on);
/** Why the cheats that are on cannot be used, or NULL if they can. */
const char *cheat_list_problem (void);

/** The Cheats page leaves the player's choice here for the game's page to pick up. */
extern cheat_start_t cheat_start;

/**
 * For the N64 engine, once the game is on the cart: address and value pairs ending in two
 * zeros, to be freed after use. NULL if none are on. `load_address` is where the console
 * puts the game's first megabyte. Unless the game `uses_pak`, it is told there are 4 MB, so
 * that it stays clear of the engine, which sits at the top of the Expansion Pak.
 */
uint32_t *cheat_list_n64 (uint32_t load_address, bool uses_pak);
/** Call once an emulator and its game are on the cart. Always leaves a table, empty unless `use` is set. */
bool cheat_list_apply (cheat_system_t system, uint32_t rom_offset, uint32_t rom_size, bool use);

#endif
