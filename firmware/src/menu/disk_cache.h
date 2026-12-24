/**
 * @file disk_cache.h
 * @brief Keeps recently read parts of the SD card in the cart's own memory
 * @ingroup menu
 */

#ifndef DISK_CACHE_H__
#define DISK_CACHE_H__

#include <stdbool.h>

/**
 * On while the menu runs, once a card is mounted. Must be off before a game is put on the
 * cart, since the game may need the same memory. Starts out off, and empty each time it is
 * switched on.
 */
void disk_cache_set (bool on);

#endif
