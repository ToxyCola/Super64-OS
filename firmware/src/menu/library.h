/**
 * @file library.h
 * @brief Finds every game on the SD card and sorts it by system
 * @ingroup menu
 */

#ifndef LIBRARY_H__
#define LIBRARY_H__

#include <stdint.h>

#include "menu_state.h"

typedef enum {
    LIBRARY_N64,
    LIBRARY_NES,
    LIBRARY_SNES,
    LIBRARY_GB,         /**< Game Boy and Game Boy Color */
    LIBRARY_HOMEBREW,
    LIBRARY_COUNT,
    LIBRARY_UNKNOWN = LIBRARY_COUNT,
} library_type_t;

/** Which files exist for a save; see views/saves.c. */
enum { LIBRARY_SAVE_MAIN = 1, LIBRARY_SAVE_PREVIOUS = 2, LIBRARY_SAVE_BACKUP = 4 };

typedef struct {
    char *path;         /**< Full path of the .sav, whether or not it exists right now */
    uint32_t size;
    uint8_t flags;
} library_save_t;

/** Called now and then during a scan with the number of games found so far. */
typedef void library_progress_t (int found);

/** Decide what an N64 ROM header (64 bytes, any byte order) belongs to. */
library_type_t library_classify_n64 (const uint8_t *header);

/** Scan once per power-on. Files already known from last time are not opened again. */
void library_scan (const char *storage_prefix, library_progress_t *progress);

/** Sorted list for one system. Entry names have no extension; use library_path() for the file. */
entry_t *library_list (library_type_t type, int *count);
const char *library_path (const entry_t *entry);

/** Saves found by the scan, by path. */
library_save_t *library_saves (int *count);

/** The game a save belongs to, or NULL. */
const char *library_game_for_save (const char *save_path);

/** True when the card holds more games than fit in memory. */
bool library_truncated (void);

#endif
