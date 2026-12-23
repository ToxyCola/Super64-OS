/**
 * @file cart3d.h
 * @brief Turns a cartridge photo into a spinning 3D cartridge
 * @ingroup ui_components
 */

#ifndef UI_COMPONENTS_CART3D_H__
#define UI_COMPONENTS_CART3D_H__

#include <stdbool.h>
#include <rdk.h>

typedef enum { CART3D_N64, CART3D_NES, CART3D_SNES, CART3D_GB } cart3d_kind_t;

typedef struct cart3d_s cart3d_t;

typedef struct {
    float x, y;         /**< Centre, in pixels */
    float scale;        /**< 1 = the photo's own size when facing the viewer */
    float angle;        /**< Rotation about the vertical axis; 0 shows the label */
    float waterline;    /**< Everything below this is hidden, with a reflection (0 = no water) */
} cart3d_view_t;

/** Build a model. The photo is changed in place and must outlive the model. NULL on failure. */
cart3d_t *cart3d_create (surface_t *photo, cart3d_kind_t kind);
void cart3d_free (cart3d_t *cart);
void cart3d_draw (const cart3d_t *cart, const cart3d_view_t *view);
int cart3d_height (const cart3d_t *cart);

/** Steady spin that lingers while the label faces the viewer. */
float cart3d_spin (float seconds);

#endif
