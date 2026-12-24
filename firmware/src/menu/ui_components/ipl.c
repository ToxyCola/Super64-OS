/**
 * @file ipl.c
 * @brief Startup-screen look: spinning emblem, water, wordmark and small header emblem
 * @ingroup ui_components
 *
 * The emblem is a plain cartridge-shaped prism. The body is convex, so culling
 * back faces is all the hidden-surface removal it needs and no Z-buffer is used.
 */

#include <math.h>
#include <string.h>

#include "../art.h"
#include "../fonts.h"
#include "../ui_components.h"
#include "constants.h"
#include "ipl.h"

#define PROFILE_POINTS  (10)
#define DISC_POINTS     (18)
#define DEPTH           (0.24f)
#define TILT            (0.24f)
#define REFLECTION_BANDS        (7)
#define REFLECTION_BAND_HEIGHT  (8)
#define CAMERA          (5.5f)

typedef struct { float x, y, z; } vec3_t;
typedef struct { float r, g, b; } rgb_t;

/* Clockwise outline, y up. */
static const float profile[PROFILE_POINTS][2] = {
    { -1.00f, -0.70f }, { -1.00f,  0.42f }, { -0.93f,  0.62f }, { -0.78f,  0.74f }, { -0.52f,  0.80f },
    {  0.52f,  0.80f }, {  0.78f,  0.74f }, {  0.93f,  0.62f }, {  1.00f,  0.42f }, {  1.00f, -0.70f },
};

static const rgb_t teal    = { 0.05f, 0.70f, 0.68f };
static const rgb_t violet  = { 0.40f, 0.26f, 0.82f };
static const rgb_t coral   = { 0.98f, 0.36f, 0.32f };
static const rgb_t amber   = { 1.00f, 0.74f, 0.14f };
static const rgb_t cream   = { 0.99f, 0.98f, 0.93f };
static const rgb_t gold    = { 0.86f, 0.70f, 0.30f };

static struct {
    float s, c, ts, tc;
    float x, y, size, colour, alpha;
    bool mirror;
    float water;    /* height of the water on the model itself */
} view;

float ui_ipl_time (void) {
    return get_ticks_ms() / 1000.0f;
}

static float aspect = 1.0f;

void ui_ipl_set_widescreen (bool enabled) {
    aspect = enabled ? 0.75f : 1.0f;
    fonts_set_widescreen(enabled);
}

float ui_ipl_aspect (void) {
    return aspect;
}

static vec3_t rotate (vec3_t p) {
    float x = p.x * view.c + p.z * view.s;
    float z = -p.x * view.s + p.z * view.c;
    return (vec3_t) { x, p.y * view.tc - z * view.ts, p.y * view.ts + z * view.tc };
}

static void project (vec3_t p, float *out) {
    /* Mirrored in the water before tilting, so the reflection leans the way a real one does. */
    if (view.mirror) p.y = 2.0f * view.water - p.y;
    p = rotate(p);
    float k = CAMERA / (CAMERA - p.z);
    out[0] = view.x + p.x * k * view.size * aspect;
    out[1] = view.y - p.y * k * view.size;
}

static void shade (rgb_t c, vec3_t normal, float *out) {
    vec3_t n = rotate(normal);
    float light = n.x * -0.35f + n.y * 0.50f + n.z * 0.79f;
    light = 0.62f + 0.42f * (light > 0 ? light : light * 0.4f);
    float white = 0.93f * light;
    float v[3] = { c.r * light, c.g * light, c.b * light };
    for (int i = 0; i < 3; i++) {
        float mixed = white + (v[i] - white) * view.colour;
        out[2 + i] = mixed > 1.0f ? 1.0f : mixed;
    }
    out[5] = view.alpha;
}

static rgb_t mix (rgb_t a, rgb_t b, float t) {
    return (rgb_t) { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
}

/* Points in order, facing the viewer when they run clockwise on screen. */
static void polygon (const vec3_t *all, const rgb_t *all_colours, int all_count, vec3_t normal) {
    float v[DISC_POINTS + 2][6];
    vec3_t points[DISC_POINTS + 2];
    rgb_t colours[DISC_POINTS + 2];
    int count = 0;

    /* Leave out whatever is under water. */
    for (int i = 0; i < all_count; i++) {
        int j = (i + 1) % all_count;
        float a = all[i].y - view.water, b = all[j].y - view.water;
        if (a >= 0) {
            points[count] = all[i];
            colours[count++] = all_colours[i];
        }
        if ((a >= 0) != (b >= 0)) {
            float t = a / (a - b);
            points[count] = (vec3_t) { all[i].x + (all[j].x - all[i].x) * t, view.water, all[i].z + (all[j].z - all[i].z) * t };
            colours[count++] = mix(all_colours[i], all_colours[j], t);
        }
    }
    if (count < 3) return;

    float area = 0;
    for (int i = 0; i < count; i++) {
        project(points[i], v[i]);
        shade(colours[i], normal, v[i]);
    }
    for (int i = 0; i < count; i++) {
        const float *a = v[i], *b = v[(i + 1) % count];
        area += a[0] * b[1] - b[0] * a[1];
    }
    if (view.mirror) area = -area;
    if (area <= 0) return;
    for (int i = 1; i + 1 < count; i++) {
        rdpq_triangle(&TRIFMT_SHADE, v[0], v[i], v[i + 1]);
    }
}

static void quad (float x0, float y0, float x1, float y1, float z, rgb_t top, rgb_t bottom) {
    float left = z > 0 ? x0 : x1, right = z > 0 ? x1 : x0;
    polygon(
        (vec3_t[]) { { left, y1, z }, { right, y1, z }, { right, y0, z }, { left, y0, z } },
        (rgb_t[]) { top, top, bottom, bottom }, 4, (vec3_t) { 0, 0, z > 0 ? 1 : -1 }
    );
}

static void disc (float cx, float cy, float radius, float z, rgb_t a, rgb_t b) {
    vec3_t p[DISC_POINTS];
    rgb_t c[DISC_POINTS];
    float dir = z > 0 ? 1.0f : -1.0f;
    for (int i = 0; i < DISC_POINTS; i++) {
        float t = i * (2.0f * (float) M_PI / DISC_POINTS);
        p[i] = (vec3_t) { cx + dir * sinf(t) * radius, cy + cosf(t) * radius, z };
        c[i] = mix(a, b, 0.5f - 0.5f * cosf(t));
    }
    polygon(p, c, DISC_POINTS, (vec3_t) { 0, 0, dir });
}

static void connector_draw (void) {
    for (int side = -1; side <= 1; side += 2) {
        quad(-0.72f, -0.84f, 0.72f, view.mirror ? -0.70f : -0.66f, side * 0.10f, gold, gold);
    }
}

static void body_draw (void) {
    vec3_t face[PROFILE_POINTS];
    rgb_t colours[PROFILE_POINTS];

    /* Connector edge, tucked underneath, so it goes first. */
    if (!view.mirror) connector_draw();

    for (int side = 1; side >= -1; side -= 2) {
        for (int i = 0; i < PROFILE_POINTS; i++) {
            int k = side > 0 ? i : PROFILE_POINTS - 1 - i;
            face[i] = (vec3_t) { profile[k][0], profile[k][1], side * DEPTH };
            float t = (profile[k][1] + 0.70f) / 1.50f;
            colours[i] = side > 0 ? mix(violet, teal, t) : mix(coral, amber, t);
        }
        polygon(face, colours, PROFILE_POINTS, (vec3_t) { 0, 0, side });
    }

    for (int i = 0; i < PROFILE_POINTS; i++) {
        const float *a = profile[i], *b = profile[(i + 1) % PROFILE_POINTS];
        float dx = b[0] - a[0], dy = b[1] - a[1], len = sqrtf(dx * dx + dy * dy);
        rgb_t ca = mix(coral, amber, (a[1] + 0.70f) / 1.50f), cb = mix(coral, amber, (b[1] + 0.70f) / 1.50f);
        polygon(
            (vec3_t[]) { { a[0], a[1], -DEPTH }, { b[0], b[1], -DEPTH }, { b[0], b[1], DEPTH }, { a[0], a[1], DEPTH } },
            (rgb_t[]) { ca, cb, cb, ca }, 4, (vec3_t) { -dy / len, dx / len, 0 }
        );
    }

    /* Label: a cream panel with a disc in it, on both sides. */
    const float z = DEPTH + 0.004f;
    quad(-0.70f, -0.42f, 0.70f, 0.52f, z, cream, cream);
    disc(0.0f, 0.05f, 0.37f, z, amber, coral);
    disc(0.0f, 0.05f, 0.13f, z, cream, cream);
    quad(-0.70f, -0.42f, 0.70f, 0.52f, -z, cream, cream);
    disc(0.0f, 0.05f, 0.37f, -z, teal, violet);
    disc(0.0f, 0.05f, 0.13f, -z, cream, cream);

    /* The reflection shows the underside. */
    if (view.mirror) connector_draw();
}

static void shade_mode (void) {
    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
    rdpq_mode_dithering(DITHER_SQUARE_SQUARE);
}

void ui_ipl_emblem_draw (const ipl_emblem_t *e) {
    view.s = sinf(e->angle);
    view.c = cosf(e->angle);
    view.ts = sinf(TILT);
    view.tc = cosf(TILT);
    view.x = e->x;
    view.y = e->y;
    view.size = e->size;
    view.colour = e->colour;

    rdpq_mode_push();
    shade_mode();

    view.water = -1000.0f;
    if (e->waterline > 0) {
        float d = (e->y - e->waterline) / e->size;
        view.water = d * CAMERA / (view.tc * CAMERA + d * view.ts);
        if (e->reflection > 0) {
            /* Fade out with depth by drawing the mirror image in thin bands. */
            view.mirror = true;
            rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
            for (int band = 0; band < REFLECTION_BANDS; band++) {
                float top = band ? e->waterline - 8 + band * REFLECTION_BAND_HEIGHT : 0;
                view.alpha = e->reflection * (1.0f - band / (float) REFLECTION_BANDS);
                rdpq_set_scissor(0, top, DISPLAY_WIDTH, e->waterline - 8 + (band + 1) * REFLECTION_BAND_HEIGHT);
                body_draw();
            }
            rdpq_mode_blender(0);
        }
        rdpq_set_scissor(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    }

    view.mirror = false;
    view.alpha = 1.0f;
    body_draw();

    rdpq_set_scissor(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    rdpq_mode_pop();
}

void ui_ipl_ripples_draw (float x, float y, float radius, float time, float strength) {
    const int segments = 28, rings = 3;
    if (strength <= 0) return;

    rdpq_mode_push();
    shade_mode();
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    for (int ring = 0; ring < rings; ring++) {
        float phase = fmodf(time * 0.28f + ring / (float) rings, 1.0f);
        float r = radius * (0.45f + 0.85f * phase);
        float alpha = strength * 0.75f * (1.0f - phase) * (phase < 0.15f ? phase / 0.15f : 1.0f);
        float inner[6], outer[6], last_inner[6], last_outer[6];
        for (int i = 0; i <= segments; i++) {
            float t = i * (2.0f * (float) M_PI / segments);
            float c = cosf(t), s = sinf(t);
            float in[6]  = { x + c * r * aspect,          y + s * r * 0.20f,            0.42f, 0.66f, 0.90f, alpha };
            float out[6] = { x + c * (r + 5.0f) * aspect, y + s * (r * 0.20f + 2.5f),   0.42f, 0.66f, 0.90f, alpha };
            memcpy(inner, in, sizeof(inner));
            memcpy(outer, out, sizeof(outer));
            if (i > 0) {
                rdpq_triangle(&TRIFMT_SHADE, last_inner, last_outer, outer);
                rdpq_triangle(&TRIFMT_SHADE, last_inner, outer, inner);
            }
            memcpy(last_inner, inner, sizeof(inner));
            memcpy(last_outer, outer, sizeof(outer));
        }
    }
    rdpq_mode_pop();
}

void ui_ipl_wordmark_draw (int y, float opacity) {
    if (opacity <= 0) return;
    uint8_t alpha = (opacity >= 1.0f) ? 0xFF : (uint8_t) (opacity * 255.0f);
    fonts_set_title_opacity(alpha);
    rdpq_text_printf(
        &(rdpq_textparms_t) { .width = DISPLAY_WIDTH, .align = ALIGN_CENTER, .char_spacing = 2 },
        FNT_TITLE, 0, y, "^00SUPER ^0164"
    );
}

void ui_ipl_wordmark_left_draw (int x, int y) {
    fonts_set_title_opacity(0xFF);
    rdpq_text_printf(&(rdpq_textparms_t) { .char_spacing = 2 }, FNT_TITLE, x, y, "^00SUPER ^0164");
}

void ui_ipl_text_draw (int style, rdpq_align_t align, int x, int y, int width, const char *text) {
    rdpq_text_print(
        &(rdpq_textparms_t) { .style_id = style, .width = width, .align = align, .wrap = WRAP_ELLIPSES },
        FNT_DEFAULT, x, y, text
    );
}

void ui_ipl_loading_draw (float progress, const char *message, const char *note) {
    const float waterline = 262.0f;
    float time = ui_ipl_time();
    if (progress < 0) progress = 0;
    if (progress > 1) progress = 1;

    ui_components_background_draw_open();
    ui_ipl_ripples_draw(DISPLAY_CENTER_X, waterline, 150.0f, time * 1.6f, 1.0f);
    /* The game's own cartridge goes in, when there is a picture of it. */
    if (art_cart()) {
        /* From standing on the water to all the way under. */
        float tall = cart3d_height(art_cart()) * 1.12f;
        cart3d_draw(art_cart(), &(cart3d_view_t) {
            .x = DISPLAY_CENTER_X, .y = waterline - tall * 0.47f + progress * (tall + 14.0f), .scale = 1.12f,
            .angle = 0.45f * sinf(time * 1.5f), .waterline = waterline,
        });
    } else ui_ipl_emblem_draw(&(ipl_emblem_t) {
        .x = DISPLAY_CENTER_X, .y = 197.0f + progress * 150.0f, .size = 84.0f,
        .angle = time * 1.6f, .colour = 1.0f, .waterline = waterline, .reflection = 0.34f,
    });

    const int x0 = DISPLAY_CENTER_X - 140, x1 = DISPLAY_CENTER_X + 140, y0 = 336;
    ui_components_box_draw(x0, y0, x1, y0 + 6, PROGRESSBAR_BG_COLOR);
    ui_components_box_draw(x0, y0, x0 + (int) (progress * (x1 - x0)), y0 + 6, PROGRESSBAR_DONE_COLOR);

    if (message) ui_ipl_text_draw(STL_GREEN, ALIGN_CENTER, VISIBLE_AREA_X0, 326, VISIBLE_AREA_WIDTH, message);
    if (note) ui_ipl_text_draw(STL_GRAY, ALIGN_CENTER, VISIBLE_AREA_X0, 430, VISIBLE_AREA_WIDTH, note);
}
