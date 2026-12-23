#include <stdarg.h>
#include "../bookkeeping.h"
#include "../fonts.h"
#include "../ui_components/constants.h"
#include "../ui_components/ipl.h"
#include "../sound.h"
#include "views.h"


typedef enum {
    BOOKKEEPING_TAB_CONTEXT_HISTORY,
    BOOKKEEPING_TAB_CONTEXT_FAVORITE,
    BOOKKEEPING_TAB_CONTEXT_NONE
} bookkeeping_tab_context_t;


static bookkeeping_tab_context_t tab_context = BOOKKEEPING_TAB_CONTEXT_NONE;
static int selected_item = -1;
static bookkeeping_item_t *item_list;
static uint16_t item_max = 0;


static void item_reset_selected(menu_t *menu) {
    selected_item = -1;

    for(uint16_t i=0; i<item_max; i++) {
        if(item_list[i].bookkeeping_type != BOOKKEEPING_TYPE_EMPTY) {
            selected_item = i;
            break;
        }
    }  
}

static void item_move_next() {
    int last = selected_item;

    do
    {
        selected_item++;

        if(selected_item >= item_max) {
            selected_item = last;
            break;
        } else if(item_list[selected_item].bookkeeping_type != BOOKKEEPING_TYPE_EMPTY) {
            sound_play_effect(SFX_CURSOR);
            break;
        }
    } while (true);  
}

static void item_move_previous() {
    int last = selected_item;
    do
    {
        selected_item--;

        if(selected_item < 0) {
            selected_item = last;
            break;
        } else if(item_list[selected_item].bookkeeping_type != BOOKKEEPING_TYPE_EMPTY) {
            sound_play_effect(SFX_CURSOR);
            break;
        }
    } while (true);
}

static void process(menu_t *menu) {
    if(menu->actions.go_down) {
        item_move_next();   
    } else if(menu->actions.go_up) {
        item_move_previous();
    } else if(menu->actions.enter && selected_item != -1) {
                
        if(tab_context == BOOKKEEPING_TAB_CONTEXT_FAVORITE) {
            menu->load.load_favorite_id = selected_item;
            menu->load.load_history_id = -1;
        } else if(tab_context == BOOKKEEPING_TAB_CONTEXT_HISTORY) {
            menu->load.load_history_id = selected_item;
            menu->load.load_favorite_id = -1;
        }           

        if(item_list[selected_item].bookkeeping_type == BOOKKEEPING_TYPE_DISK) {
            menu->next_mode = MENU_MODE_LOAD_DISK;
            sound_play_effect(SFX_ENTER);
        } else if(item_list[selected_item].bookkeeping_type == BOOKKEEPING_TYPE_PATCH) {
            menu->next_mode = MENU_MODE_LOAD_ROM_PATCH;
            sound_play_effect(SFX_ENTER);
        } else if(item_list[selected_item].bookkeeping_type == BOOKKEEPING_TYPE_EMULATED) {
            menu_open_game(menu, path_get(item_list[selected_item].primary_path));
            sound_play_effect(SFX_ENTER);
        } else if(item_list[selected_item].bookkeeping_type == BOOKKEEPING_TYPE_ROM) {
            if (menu->load.rom_patch_selecting_rom) {
                rom_info_free_meta(&menu->load.rom_info);
                path_free(menu->load.rom_path);
                menu->load.rom_path = path_clone(item_list[selected_item].primary_path);
                menu->load.load_history_id = -1;
                menu->load.load_favorite_id = -1;
                menu->load.rom_patch_selecting_rom = false;
                menu->load.rom_patch_rom_selected = true;
                menu->next_mode = MENU_MODE_LOAD_ROM_PATCH;
            } else {
                menu->next_mode = MENU_MODE_LOAD_ROM;
            }
            sound_play_effect(SFX_ENTER);
        }
    } else if (menu->actions.back) {
        menu->next_mode = MENU_MODE_PREMENU;
        sound_play_effect(SFX_EXIT);
    } else if (menu->actions.go_left || menu->actions.go_right) {
        int tab = (tab_context == BOOKKEEPING_TAB_CONTEXT_FAVORITE) ? MENU_TAB_FAVORITES : MENU_TAB_RECENT;
        menu_go_tab(menu, tab + (menu->actions.go_right ? 1 : -1));
        sound_play_effect(SFX_CURSOR);
    }else if(tab_context == BOOKKEEPING_TAB_CONTEXT_FAVORITE && menu->actions.options && selected_item != -1) {
        bookkeeping_favorite_remove(&menu->bookkeeping, selected_item);
        item_reset_selected(menu);
        sound_play_effect(SFX_SETTING);
    }
}

static void draw_list(menu_t *menu, surface_t *display) {
    const int row_height = 22;
    const int x = VISIBLE_AREA_X0 + TEXT_MARGIN_HORIZONTAL;
    int y = VISIBLE_AREA_Y0 + TEXT_MARGIN_VERTICAL + TAB_HEIGHT + TEXT_OFFSET_VERTICAL;
    bool empty = true;

    for (uint16_t i = 0; i < item_max; i++) {
        if (item_list[i].bookkeeping_type == BOOKKEEPING_TYPE_EMPTY || !path_has_value(item_list[i].primary_path)) {
            continue;
        }
        empty = false;

        if (i == selected_item) {
            ui_components_box_draw(
                FILE_LIST_HIGHLIGHT_X, y,
                FILE_LIST_HIGHLIGHT_X + FILE_LIST_HIGHLIGHT_WIDTH, y + row_height,
                FILE_LIST_HIGHLIGHT_COLOR
            );
        }

        bool second = path_has_value(item_list[i].secondary_path);
        char name[256];
        snprintf(name, sizeof(name), "%s", path_last_get(item_list[i].primary_path));
        char *dot = strrchr(name, '.');
        if (dot && dot != name) *dot = 0;
        int width = VISIBLE_AREA_WIDTH - (TEXT_MARGIN_HORIZONTAL * 2);
        ui_ipl_text_draw(STL_DEFAULT, ALIGN_LEFT, x, y + 16, second ? 330 : width, name);
        if (second) {
            ui_ipl_text_draw(STL_GRAY, ALIGN_RIGHT, x + 340, y + 16, width - 340, path_last_get(item_list[i].secondary_path));
        }
        y += row_height;
    }

    if (empty) {
        ui_ipl_text_draw(STL_GRAY, ALIGN_LEFT, x, y + 16, VISIBLE_AREA_WIDTH,
            tab_context == BOOKKEEPING_TAB_CONTEXT_FAVORITE
                ? "Nothing here yet. Press R on a game's page to add it."
                : "Games you play will show up here.");
    }
}

static void draw(menu_t *menu, surface_t *display) {
    rdpq_attach(display, NULL);

    ui_components_background_draw();

    if(tab_context == BOOKKEEPING_TAB_CONTEXT_FAVORITE) {
        ui_components_tabs_common_draw(MENU_TAB_FAVORITES);
    } else if(tab_context == BOOKKEEPING_TAB_CONTEXT_HISTORY) {
        ui_components_tabs_common_draw(MENU_TAB_RECENT);
    }

    ui_components_layout_draw_tabbed();

    draw_list(menu, display);

    ui_components_actions_bar_text_draw(
        STL_DEFAULT,
        ALIGN_LEFT, VALIGN_TOP,
        "%s",
        (selected_item != -1) ? "^01A^00 Play" : ""
    );

    ui_components_actions_bar_text_draw(
        STL_DEFAULT,
        ALIGN_RIGHT, VALIGN_TOP,
        "%s",
        (tab_context == BOOKKEEPING_TAB_CONTEXT_FAVORITE && selected_item != -1) ? "^01R^00 Remove" : ""
    );

    rdpq_detach_show();   
}

void view_favorite_init (menu_t *menu) {
    tab_context = BOOKKEEPING_TAB_CONTEXT_FAVORITE;
    menu->list_mode = MENU_MODE_FAVORITE;
    item_list = menu->bookkeeping.favorite_items;
    item_max = FAVORITES_COUNT;

    item_reset_selected(menu);
}

void view_favorite_display (menu_t *menu, surface_t *display) {
    process(menu);
    draw(menu, display); 
}

void view_history_init (menu_t *menu) {
    tab_context = BOOKKEEPING_TAB_CONTEXT_HISTORY;
    menu->list_mode = MENU_MODE_HISTORY;
    item_list = menu->bookkeeping.history_items;
    item_max = HISTORY_COUNT;

    item_reset_selected(menu);
}

void view_history_display (menu_t *menu, surface_t *display) {
    process(menu);
    draw(menu, display); 
}
