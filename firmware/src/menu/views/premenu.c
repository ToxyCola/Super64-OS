/**
 * @file premenu.c
 * @brief Start menu: four big tiles between the startup animation and everything else
 * @ingroup view
 */

#include <stdio.h>
#include <string.h>

#include <libcart/cart.h>

#include "../bookkeeping.h"
#include "../fonts.h"
#include "../sound.h"
#include "../ui_components/constants.h"
#include "../ui_components/ipl.h"
#include "flashcart/ed64/ed64_vseries.h"
#include "views.h"

#define TILES           (4)
#define TILE_W          (212)
#define TILE_H          (148)
#define COLUMN_X        (142)   /* tile centres, from the middle of the screen */
#define ROW_0           (170)
#define ROW_1           (338)
#define HEADER_H        (72)
#define SLIDE_SECONDS   (0.35f)

enum { GAMES, SAVES, SETTINGS, HOMEBREW };

static const char *files[TILES] = {
    "rom:/menu/sprites/tile_games.sprite", "rom:/menu/sprites/tile_saves.sprite",
    "rom:/menu/sprites/tile_settings.sprite", "rom:/menu/sprites/tile_homebrew.sprite",
};

static sprite_t *tiles[TILES], *header;
static float grown[TILES];
static float entered, last_time;
static int selected = GAMES;
static bool seen;

static path_t *last_game (menu_t *menu) {
    bookkeeping_item_t *item = &menu->bookkeeping.history_items[0];
    bool game = item->bookkeeping_type == BOOKKEEPING_TYPE_ROM || item->bookkeeping_type == BOOKKEEPING_TYPE_EMULATED;
    return (game && path_has_value(item->primary_path)) ? item->primary_path : NULL;
}

static void images_free (void) {
    rspq_wait();
    for (int i = 0; i < TILES; i++) {
        if (tiles[i]) sprite_free(tiles[i]);
        tiles[i] = NULL;
    }
    if (header) sprite_free(header);
    header = NULL;
}

static void process (menu_t *menu) {
    int target = selected;
    if (menu->actions.go_left) target &= ~1;
    else if (menu->actions.go_right) target |= 1;
    else if (menu->actions.go_up) target &= ~2;
    else if (menu->actions.go_down) target |= 2;

    if (target != selected) {
        selected = target;
        sound_play_effect(SFX_CURSOR);
    } else if (menu->actions.enter) {
        switch (selected) {
            case GAMES: menu_go_games(menu); break;
            case SAVES: menu->next_mode = MENU_MODE_SAVES; break;
            case SETTINGS: menu->next_mode = MENU_MODE_SETTINGS_EDITOR; break;
            case HOMEBREW: menu_go_homebrew(menu); break;
        }
        sound_play_effect(SFX_ENTER);
    } else if (menu->actions.settings && last_game(menu)) {
        menu_open_game(menu, path_get(last_game(menu)));
        sound_play_effect(SFX_ENTER);
    }
}

static void draw_sky (void) {
    if (ui_night) {
        ui_sky_draw(DISPLAY_CENTER_X + 236 * ui_ipl_aspect(), 50, 22);
        return;
    }
    const float top[3] = { 0.90f, 0.95f, 1.0f }, bottom[3] = { 0.76f, 0.86f, 0.98f };
    float v[4][6] = {
        { 0, 0, top[0], top[1], top[2], 1 }, { DISPLAY_WIDTH, 0, top[0], top[1], top[2], 1 },
        { DISPLAY_WIDTH, DISPLAY_HEIGHT, bottom[0], bottom[1], bottom[2], 1 }, { 0, DISPLAY_HEIGHT, bottom[0], bottom[1], bottom[2], 1 },
    };
    rdpq_mode_push();
    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
    rdpq_mode_dithering(DITHER_SQUARE_SQUARE);
    rdpq_triangle(&TRIFMT_SHADE, v[0], v[1], v[2]);
    rdpq_triangle(&TRIFMT_SHADE, v[0], v[2], v[3]);
    rdpq_mode_pop();
}

/* White rounded frame behind the chosen tile. */
static void draw_frame (float x, float y, float w, float h, float r) {
    rdpq_mode_push();
    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
    rdpq_set_prim_color(RGBA32(0xFF, 0xFF, 0xFF, 0xFF));
    const float aspect = ui_ipl_aspect();
    float centre[2] = { x, y }, first[2], previous[2], p[2];
    for (int i = 0; i <= 24; i++) {
        if (i < 24) {
            int corner = i / 6;
            float a = (corner * 90.0f + (i % 6) * 18.0f) * (float) M_PI / 180.0f;
            float sx = (corner == 0 || corner == 3) ? 1 : -1, sy = (corner < 2) ? 1 : -1;
            p[0] = x + (sx * (w / 2 - r) + cosf(a) * r) * aspect;
            p[1] = y + sy * (h / 2 - r) + sinf(a) * r;
        } else {
            memcpy(p, first, sizeof(p));
        }
        if (i == 0) memcpy(first, p, sizeof(p));
        else rdpq_triangle(&TRIFMT_FILL, centre, previous, p);
        memcpy(previous, p, sizeof(p));
    }
    rdpq_mode_pop();
}

static void draw_tile (int i, float slide) {
    if (!tiles[i]) return;
    float x = DISPLAY_CENTER_X + ((i & 1) ? 1 : -1) * (COLUMN_X + slide * 260.0f) * ui_ipl_aspect();
    float y = (i & 2) ? ROW_1 : ROW_0;
    float scale = 1.0f + 0.05f * grown[i];
    if (i == selected) {
        float pulse = 5.0f + 1.5f * sinf(ui_ipl_time() * 4.0f);
        draw_frame(x, y, TILE_W * scale + pulse * 2, TILE_H * scale + pulse * 2, 16.0f);
    }
    rdpq_mode_push();
    rdpq_set_mode_standard();
    rdpq_mode_alphacompare(1);
    if (scale != 1.0f || ui_ipl_aspect() != 1.0f) rdpq_mode_filter(FILTER_BILINEAR);
    rdpq_sprite_blit(tiles[i], x, y, &(rdpq_blitparms_t) {
        .cx = TILE_W / 2, .cy = TILE_H / 2, .scale_x = scale * ui_ipl_aspect(), .scale_y = scale,
    });
    rdpq_mode_pop();
}

static bool draw_save_report (void) {
    if (cart_type != CART_ED) return false;

    const ed64_vseries_save_report_t *report = ed64_vseries_get_save_report();
    const char *text, *help = NULL;
    char line[192];
    switch (report->result) {
        case ED64_SAVE_COPIED:
        case ED64_SAVE_UNCHANGED:
            text = "Saved: %s";
            break;
        case ED64_SAVE_LOST_POWER:
            text = "Not saved: %s";
            help = "Press RESET before turning the power off next time";
            break;
        case ED64_SAVE_FAILED:
            text = "Could not write the save for %s";
            help = "Press RESET to try again before starting another game";
            break;
        default:
            return false;
    }
    snprintf(line, sizeof(line), text, report->name);
    if (help) {
        ui_ipl_text_draw(STL_RED, ALIGN_CENTER, VISIBLE_AREA_X0, 434, VISIBLE_AREA_WIDTH, line);
        ui_ipl_text_draw(STL_DEFAULT, ALIGN_CENTER, VISIBLE_AREA_X0, 452, VISIBLE_AREA_WIDTH, help);
        return true;
    }
    ui_ipl_text_draw(STL_GREEN, ALIGN_RIGHT, 300, 50, VISIBLE_AREA_X1 - TEXT_MARGIN_HORIZONTAL - 300 - (ui_night ? 90 : 0), line);
    return false;
}

static void draw (menu_t *menu, surface_t *d, float now) {
    float left = 1.0f - now / SLIDE_SECONDS;
    float slide = left > 0 ? left * left : 0;

    rdpq_attach(d, NULL);
    draw_sky();

    ui_ipl_emblem_draw(&(ipl_emblem_t) {
        .x = DISPLAY_CENTER_X, .y = (ROW_0 + ROW_1) / 2 + 4, .size = 112.0f, .angle = ui_ipl_time() * 0.9f, .colour = 0.72f,
    });

    if (header && !ui_night) {
        rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_sprite_blit(header, 0, 0, &(rdpq_blitparms_t) { .scale_x = DISPLAY_WIDTH / 32.0f });
        rdpq_mode_pop();
    }
    ui_ipl_wordmark_left_draw(VISIBLE_AREA_X0 + TEXT_MARGIN_HORIZONTAL, 59);

    for (int i = 0; i < TILES; i++) if (i != selected) draw_tile(i, slide);
    draw_tile(selected, slide);

    bool busy = draw_save_report();
    path_t *last = last_game(menu);
    if (last && !busy) {
        char name[96], line[128];
        snprintf(name, sizeof(name), "%s", path_last_get(last));
        char *dot = strrchr(name, '.');
        if (dot) *dot = 0;
        snprintf(line, sizeof(line), "START  Continue %s", name);
        ui_ipl_text_draw(STL_DEFAULT, ALIGN_CENTER, VISIBLE_AREA_X0, 446, VISIBLE_AREA_WIDTH, line);
    }
    rdpq_detach_show();
}

void view_premenu_init (menu_t *menu) {
    /* Settings, game pages and errors opened from here come back here. */
    menu->list_mode = MENU_MODE_PREMENU;
    for (int i = 0; i < TILES; i++) {
        if (!tiles[i]) tiles[i] = sprite_load(files[i]);
        grown[i] = 0;
    }
    if (!header) header = sprite_load("rom:/menu/sprites/header.sprite");
    entered = last_time = ui_ipl_time();
    if (seen) entered -= SLIDE_SECONDS;
    seen = true;
}

void view_premenu_display (menu_t *menu, surface_t *display) {
    process(menu);

    float time = ui_ipl_time(), step = (time - last_time) * 9.0f;
    last_time = time;
    for (int i = 0; i < TILES; i++) {
        float target = (i == selected) ? 1.0f : 0.0f;
        grown[i] += (target - grown[i]) * (step < 1.0f ? step : 1.0f);
    }
    draw(menu, display, time - entered);

    if (menu->next_mode != MENU_MODE_PREMENU) images_free();
}
