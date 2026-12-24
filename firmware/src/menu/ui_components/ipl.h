/**
 * @file ipl.h
 * @brief Startup-screen look: spinning emblem, water, wordmark and small header emblem
 * @ingroup ui_components
 */

#ifndef UI_COMPONENTS_IPL_H__
#define UI_COMPONENTS_IPL_H__

#include <stdbool.h>
#include <rdk.h>

/** @brief Emblem placement. */
typedef struct {
    float x, y;         /**< Centre, in pixels */
    float size;         /**< Half-width in pixels when facing the viewer */
    float angle;        /**< Rotation about the vertical axis, in radians */
    float colour;       /**< 0 = blank white, 1 = full colour */
    float waterline;    /**< Everything below this is hidden (0 = no water) */
    float reflection;   /**< Opacity of the mirror image under the waterline */
} ipl_emblem_t;

void ui_ipl_emblem_draw (const ipl_emblem_t *emblem);
void ui_ipl_ripples_draw (float x, float y, float radius, float time, float strength);
void ui_ipl_wordmark_draw (int y, float opacity);
/** Smaller-screen use: same wordmark, left aligned. */
void ui_ipl_wordmark_left_draw (int x, int y);
void ui_ipl_text_draw (int style, rdpq_align_t align, int x, int y, int width, const char *text);

/** Whole-screen "cartridge sinks in" loading view. Draws into the attached surface. */
void ui_ipl_loading_draw (float progress, const char *message, const char *note);

/**
 * Anamorphic widescreen for the menu itself: draw everything 3/4 as wide, so it looks
 * right on a 16:9 TV set to stretch the picture. Games are not affected.
 */
void ui_ipl_set_widescreen (bool enabled);

/** Dark mode: a night sky over a late sunset, with light text. */
void ui_set_night (bool enabled);
/** The sky itself. A radius of 0 leaves the moon out. */
void ui_sky_draw (float moon_x, float moon_y, float moon_radius);

/** Horizontal scale for anything that has to keep its shape: 1.0, or 0.75 in widescreen. */
float ui_ipl_aspect (void);

/** Seconds since power-on, for animation. */
float ui_ipl_time (void);

#endif
