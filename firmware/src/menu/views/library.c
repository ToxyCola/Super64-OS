/**
 * @file library.c
 * @brief N64 / NES / SNES / Homebrew tabs
 * @ingroup view
 */

#include <string.h>

#include "../art.h"
#include "../fonts.h"
#include "../library.h"
#include "../sound.h"
#include "../ui_components/constants.h"
#include "../ui_components/ipl.h"
#include "utils/fs.h"
#include "views.h"

static library_type_t current = LIBRARY_N64;
static int last_tab = MENU_TAB_N64;
static int selected[LIBRARY_COUNT];

static const char *empty_messages[LIBRARY_COUNT] = {
    [LIBRARY_N64]      = "No N64 games found. Copy .z64, .n64 or .v64 files to the SD card.",
    [LIBRARY_NES]      = "No NES games found. Copy .nes files to the SD card.",
    [LIBRARY_SNES]     = "No SNES games found. Copy .sfc or .smc files to the SD card.",
    [LIBRARY_GB]       = "No Game Boy games found. Copy .gb or .gbc files to the SD card.",
    [LIBRARY_HOMEBREW] = "No homebrew found. Copy homebrew .z64 files to the SD card.",
};

void menu_go_tab (menu_t *menu, int tab) {
    tab = (tab + MENU_TAB_COUNT) % MENU_TAB_COUNT;
    last_tab = tab;
    switch (tab) {
        case MENU_TAB_RECENT: menu->next_mode = MENU_MODE_HISTORY; break;
        case MENU_TAB_FAVORITES: menu->next_mode = MENU_MODE_FAVORITE; break;
        case MENU_TAB_FILES: menu->next_mode = MENU_MODE_BROWSER; break;
        default:
            current = (library_type_t) (tab - MENU_TAB_N64);
            menu->next_mode = MENU_MODE_LIBRARY;
            break;
    }
}

void menu_go_games (menu_t *menu) {
    menu_go_tab(menu, last_tab);
}

void menu_go_homebrew (menu_t *menu) {
    current = LIBRARY_HOMEBREW;
    menu->next_mode = MENU_MODE_LIBRARY;
}

static void draw_scanning (int found) {
    surface_t *d = display_try_get();
    if (!d) return;
    char line[48];
    snprintf(line, sizeof(line), "Looking for games...  %d", found);
    rdpq_attach(d, NULL);
    ui_components_background_draw_open();
    ui_ipl_ripples_draw(DISPLAY_CENTER_X, 268, 150, ui_ipl_time(), 1.0f);
    ui_ipl_emblem_draw(&(ipl_emblem_t) {
        .x = DISPLAY_CENTER_X, .y = 202, .size = 84, .angle = ui_ipl_time() * 1.6f, .colour = 1.0f,
        .waterline = 268, .reflection = 0.34f,
    });
    ui_ipl_text_draw(STL_GREEN, ALIGN_CENTER, VISIBLE_AREA_X0, 340, VISIBLE_AREA_WIDTH, line);
    rdpq_detach_show();
}

static void process (menu_t *menu) {
    component_context_menu_t *settings = browser_settings_menu();
    if (ui_components_context_menu_process(menu, settings)) return;

    int count;
    entry_t *list = library_list(current, &count);
    int *row = &selected[current];
    int step = menu->actions.go_fast ? 10 : 1;

    if (menu->actions.go_up || menu->actions.go_down) {
        int target = *row + (menu->actions.go_up ? -step : step);
        if (target < 0) target = 0;
        if (target >= count) target = count - 1;
        if (count > 0 && target != *row) {
            *row = target;
            sound_play_effect(SFX_CURSOR);
        }
    } else if (current != LIBRARY_HOMEBREW && (menu->actions.go_right || menu->actions.go_left)) {
        menu_go_tab(menu, MENU_TAB_N64 + current + (menu->actions.go_right ? 1 : -1));
        sound_play_effect(SFX_CURSOR);
    } else if (menu->actions.enter && count > 0) {
        menu_open_game(menu, library_path(&list[*row]));
        sound_play_effect(SFX_ENTER);
    } else if (menu->actions.back) {
        menu->next_mode = MENU_MODE_PREMENU;
        sound_play_effect(SFX_EXIT);
    } else if (menu->actions.settings) {
        ui_components_context_menu_show(settings);
        sound_play_effect(SFX_SETTING);
    }
}

static void draw (menu_t *menu, surface_t *d) {
    int count;
    entry_t *list = library_list(current, &count);

    rdpq_attach(d, NULL);
    ui_components_background_draw();
    if (current == LIBRARY_HOMEBREW) ui_components_tabs_draw((const char *[]) { "Homebrew" }, 1, 0, 0);
    else ui_components_tabs_common_draw(MENU_TAB_N64 + current);
    ui_components_layout_draw_tabbed();

    bool art = count && art_available(menu->storage_prefix);
    if (art) {
        art_select(menu->storage_prefix, library_path(&list[selected[current]]));
        ui_components_file_list_set_margin(ART_SIZE * ui_ipl_aspect() + 20);
    }
    ui_components_file_list_draw(list, count, count ? selected[current] : -1, LIST_ENTRIES, false, NULL, empty_messages[current]);
    ui_components_file_list_set_margin(0);
    if (art) art_draw();

    ui_components_actions_bar_text_draw(
        STL_DEFAULT, ALIGN_LEFT, VALIGN_TOP,
        "%s^01B^00 Back\n^%02X%s",
        count ? "^01A^00 Play    " : "", STL_GRAY,
        library_truncated() ? "Too many games to list them all; the rest are under Files" : ""
    );
    char position[32] = "";
    if (count) snprintf(position, sizeof(position), "%d / %d", selected[current] + 1, count);
    ui_components_actions_bar_text_draw(
        STL_DEFAULT, ALIGN_RIGHT, VALIGN_TOP,
        "^%02X%s    ^01START^00 Menu", STL_GRAY, position
    );

    ui_components_context_menu_draw(browser_settings_menu());
    rdpq_detach_show();
}

void menu_library_scan (menu_t *menu) {
    library_scan(menu->storage_prefix, draw_scanning);
}

void view_library_init (menu_t *menu) {
    menu->list_mode = MENU_MODE_LIBRARY;
    ui_components_context_menu_init(browser_settings_menu());
    menu_library_scan(menu);
}

void view_library_display (menu_t *menu, surface_t *display) {
    process(menu);
    draw(menu, display);
    if (menu->next_mode == MENU_MODE_LIBRARY) art_poll();
}
