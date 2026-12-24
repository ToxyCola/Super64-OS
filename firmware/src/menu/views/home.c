/**
 * @file home.c
 * @brief Startup animation: the emblem rises, then the start menu opens
 * @ingroup view
 */

#include <math.h>

#include "../fonts.h"
#include "../sound.h"
#include "../ui_components/constants.h"
#include "../ui_components/ipl.h"
#include "views.h"

#define WATERLINE       (268.0f)
#define REST_Y          (196.0f)   /* just touching the water */
#define RISE_START      (0.25f)
#define RISE_SECONDS    (1.8f)
#define COLOUR_START    (1.3f)
#define COLOUR_SECONDS  (1.1f)
#define TITLE_START     (2.3f)
#define TITLE_SECONDS   (0.6f)
#define INTRO_SECONDS   (3.4f)

static float started = -1.0f;
static bool chimed = false;

static float ramp (float now, float start, float length) {
    float t = (now - start) / length;
    if (t <= 0) return 0;
    if (t >= 1) return 1;
    return t * t * (3.0f - 2.0f * t);
}

static void process (menu_t *menu, float now) {
    bool pressed = menu->actions.enter || menu->actions.back || menu->actions.settings || menu->actions.options;
    if (now >= INTRO_SECONDS || pressed) menu->next_mode = MENU_MODE_PREMENU;
}

static void draw (surface_t *d, float now) {
    float rise = ramp(now, RISE_START, RISE_SECONDS);
    float colour = ramp(now, COLOUR_START, COLOUR_SECONDS);

    rdpq_attach(d, NULL);
    ui_components_background_draw_open();

    ui_ipl_ripples_draw(DISPLAY_CENTER_X, WATERLINE, 170.0f, now, 1.0f);
    ui_ipl_emblem_draw(&(ipl_emblem_t) {
        .x = DISPLAY_CENTER_X,
        .y = REST_Y + (1.0f - rise) * 190.0f,
        .size = 92.0f,
        .angle = (1.0f - rise) * 7.0f + now * 0.9f,
        .colour = colour,
        .waterline = WATERLINE,
        .reflection = 0.34f * rise,
    });
    ui_ipl_wordmark_draw(352, ramp(now, TITLE_START, TITLE_SECONDS));

    rdpq_detach_show();
}

void view_home_init (menu_t *menu) {
    if (started < 0) {
        started = ui_ipl_time();
    }
}

void view_home_display (menu_t *menu, surface_t *display) {
    float now = ui_ipl_time() - started;
    if (!chimed && now >= RISE_START) {
        chimed = true;
        sound_play_effect(SFX_STARTUP);
    }
    process(menu, now);
    draw(display, ui_ipl_time() - started);
}
