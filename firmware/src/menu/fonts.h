/**
 * @file fonts.h
 * @brief Menu fonts
 * @ingroup menu 
 */

#ifndef FONTS_H__
#define FONTS_H__

/**
 * @brief Font type enumeration.
 * 
 * This enumeration defines the different types of fonts that can be used
 * in the menu system.
 */
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    FNT_DEFAULT = 1, /**< Default font type */
    FNT_TITLE,       /**< Large title font (wordmark glyphs only) */
} menu_font_type_t;

/**
 * @brief Font style enumeration.
 * 
 * This enumeration defines the different styles of fonts that can be used
 * in the menu system.
 */
typedef enum {
    STL_DEFAULT = 0, /**< Default font style */
    STL_GREEN,       /**< Green font style */
    STL_BLUE,        /**< Blue font style */
    STL_YELLOW,      /**< Yellow font style */
    STL_ORANGE,      /**< Orange font style */
    STL_RED,         /**< Red font style */
    STL_GRAY,        /**< Gray font style */
} menu_font_style_t;

/**
 * @brief Initialize fonts.
 * 
 * This function initializes the fonts used in the menu system. It can load
 * custom fonts from the specified path.
 * 
 * @param custom_font_path Path to the custom font file.
 */
void fonts_init(char *custom_font_path);

/** @brief Swap to the narrow fonts used for anamorphic widescreen, or back. */
void fonts_set_widescreen(bool enabled);

/** @brief Fade the wordmark. */
void fonts_set_title_opacity(uint8_t alpha);

/** Text colours for the normal or dark look, whichever is on. */
void fonts_update_colours (void);

#endif /* FONTS_H__ */
