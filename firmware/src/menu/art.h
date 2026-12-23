/**
 * @file art.h
 * @brief Box and cartridge pictures prepared by Super64 Manager
 * @ingroup menu
 *
 * Pictures live in menu/art/box and menu/art/cart as <X>/<XXXXXXXX>.IMG, where the
 * name is the FNV-1a hash of the game's lower-cased file name and X its first digit.
 * File layout, big endian: "S64A", u16 width, u16 height, 8 zero bytes, RGBA5551 pixels.
 */

#ifndef ART_H__
#define ART_H__

#include <stdbool.h>

#include "ui_components/cart3d.h"

/** Largest picture, and so the width of the art column on a 4:3 screen. */
#define ART_SIZE    (160)

/** Ask for a game's pictures. Loading waits until the selection rests on it. NULL for none. */
void art_select (const char *storage_prefix, const char *path);

/** Do a little loading. Call once per frame. */
void art_poll (void);

/** Draw the art column at the right-hand side. Returns its width, or 0 with nothing to show. */
int art_draw (void);

/** True when the card has any prepared art at all. */
bool art_available (const char *storage_prefix);

/** The selected game's cartridge model, or NULL. */
const cart3d_t *art_cart (void);

void art_free (void);

#endif
