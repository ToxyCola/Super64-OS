/**
 * @file sky.c
 * @brief Dark mode's background: a late sunset under a night sky with stars and a moon
 * @ingroup ui_components
 */

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "../fonts.h"
#include "../ui_components.h"
#include "constants.h"
#include "ipl.h"

#define STARS       (140)
#define STAR_FLOOR  (300)       /* none below this: the sunset is too bright there */
#define ARC         (14)

typedef struct { float y, r, g, b; } stop_t;

/* Dark enough all the way down for white text. */
static const stop_t stops[] = {
    {   0, 0.050f, 0.025f, 0.140f },
    { 170, 0.130f, 0.060f, 0.270f },
    { 290, 0.290f, 0.105f, 0.360f },
    { 380, 0.520f, 0.170f, 0.330f },
    { 435, 0.740f, 0.290f, 0.220f },
    { 480, 0.900f, 0.450f, 0.160f },
};

bool ui_night;

void ui_set_night (bool enabled) {
    if (ui_night == enabled) return;
    rspq_wait();
    ui_night = enabled;
    fonts_update_colours();
}

static void gradient_draw (void) {
    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
    rdpq_mode_dithering(DITHER_SQUARE_SQUARE);
    for (int i = 0; i + 1 < (int) (sizeof(stops) / sizeof(stops[0])); i++) {
        const stop_t *a = &stops[i], *b = &stops[i + 1];
        float v[4][6] = {
            { 0, a->y, a->r, a->g, a->b, 1 }, { DISPLAY_WIDTH, a->y, a->r, a->g, a->b, 1 },
            { DISPLAY_WIDTH, b->y, b->r, b->g, b->b, 1 }, { 0, b->y, b->r, b->g, b->b, 1 },
        };
        rdpq_triangle(&TRIFMT_SHADE, v[0], v[1], v[2]);
        rdpq_triangle(&TRIFMT_SHADE, v[0], v[2], v[3]);
    }
}

static void stars_draw (float time) {
    uint32_t seed = 0x5364;
    rdpq_set_mode_fill(RGBA32(0, 0, 0, 0xFF));
    for (int i = 0; i < STARS; i++) {
        seed = seed * 1103515245u + 12345u;
        int x = (seed >> 8) % DISPLAY_WIDTH;
        seed = seed * 1103515245u + 12345u;
        float depth = ((seed >> 8) & 1023) / 1023.0f;
        int y = depth * STAR_FLOOR;
        seed = seed * 1103515245u + 12345u;
        float size = ((seed >> 8) & 255) / 255.0f;
        bool large = size > 0.90f;

        float light = (0.24f + 0.36f * size * size + (large ? 0.35f : 0)) * (1.0f - 0.65f * depth);
        light *= 0.82f + 0.18f * sinf(time * (0.7f + size * 1.6f) + i * 2.4f);
        /* On top of the sky's own colour, a little warmer or cooler from star to star. */
        float warm = (i % 3 == 0) ? 0.12f : 0;
        float r = 0.12f + light, g = 0.08f + light * (1.0f - warm), b = 0.24f + light * (1.0f - warm * 2);
        rdpq_set_fill_color(RGBA32((int) (fminf(r, 1) * 255), (int) (fminf(g, 1) * 255), (int) (fminf(b, 1) * 255), 0xFF));
        /* Two lines tall, or an interlaced picture makes them flicker. */
        rdpq_fill_rectangle(x, y, x + 2, y + 2);
        if (large) {
            rdpq_fill_rectangle(x - 1, y, x + 3, y + 2);
            rdpq_fill_rectangle(x, y - 1, x + 2, y + 3);
        }
    }
}

static void moon_draw (float x, float y, float r) {
    const float aspect = ui_ipl_aspect(), lean_s = sinf(-0.45f), lean_c = cosf(-0.45f);

    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);

    /* A soft glow, then the unlit part of the disc, just visible. */
    for (int pass = 0; pass < 2; pass++) {
        float radius = pass ? r : r * 2.6f, middle = pass ? 0.13f : 0.24f, edge = pass ? 0.13f : 0;
        float centre[6] = { x, y, 0.95f, 0.80f, 0.85f, middle }, last[6];
        for (int i = 0; i <= ARC * 2; i++) {
            float t = i * ((float) M_PI / ARC);
            float p[6] = { x + cosf(t) * radius * aspect, y + sinf(t) * radius, 0.80f, 0.60f, 0.85f, edge };
            if (i > 0) rdpq_triangle(&TRIFMT_SHADE, centre, last, p);
            memcpy(last, p, sizeof(last));
        }
    }

    /* The crescent, between the moon's edge and the shadow's. */
    rdpq_mode_blender(0);
    rdpq_mode_antialias(AA_STANDARD);
    float last[2][6];
    for (int i = 0; i <= ARC; i++) {
        float t = ((float) i / ARC - 0.5f) * (float) M_PI;
        float shine = 0.5f - 0.5f * sinf(t);
        float p[2][6];
        for (int k = 0; k < 2; k++) {
            float px = cosf(t) * r * (k ? 0.38f : 1.0f), py = sinf(t) * r;
            p[k][0] = x + (px * lean_c - py * lean_s) * aspect;
            p[k][1] = y + px * lean_s + py * lean_c;
            p[k][2] = k ? 0.93f : 1.0f;
            p[k][3] = (k ? 0.82f : 0.94f) + 0.04f * shine;
            p[k][4] = (k ? 0.70f : 0.80f) + 0.10f * shine;
            p[k][5] = 1;
        }
        if (i > 0) {
            rdpq_triangle(&TRIFMT_SHADE, last[0], p[0], p[1]);
            rdpq_triangle(&TRIFMT_SHADE, last[0], p[1], last[1]);
        }
        memcpy(last, p, sizeof(last));
    }
}

void ui_sky_draw (float moon_x, float moon_y, float moon_radius) {
    rdpq_mode_push();
    gradient_draw();
    stars_draw(ui_ipl_time());
    if (moon_radius > 0) moon_draw(moon_x, moon_y, moon_radius);
    rdpq_mode_pop();
}
