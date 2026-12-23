/**
 * @file cheats.c
 * @brief One game's cheats: switch them on or off, then start with or without them
 * @ingroup view
 */

#include <math.h>
#include <string.h>

#include "../cheat_list.h"
#include "../fonts.h"
#include "../sound.h"
#include "../ui_components/constants.h"
#include "../ui_components/ipl.h"
#include "utils/fs.h"
#include "views.h"

#define ROWS        (15)
#define ROW_HEIGHT  (20)
#define ROW_Y       (112)

static menu_mode_t return_mode;
static char game_name[256];
static int at;
static const char *message;
static float selected_since;

/** The selected name slides along when it is too long for the row. */
static void draw_selected_name (const char *name, int x, int y, int width) {
    static float text_width;
    float time = ui_ipl_time() - selected_since - 1.0f, shift = 0;
    if (time < 0) {
        /* Measured during the first second, while it stands still. */
        rdpq_paragraph_t *p = rdpq_paragraph_build(&(rdpq_textparms_t) { .style_id = STL_DEFAULT, .wrap = WRAP_NONE }, FNT_DEFAULT, name, &(int) { strlen(name) });
        text_width = ceilf(p->advance_x);
        rdpq_paragraph_free(p);
        time = 0;
    }
    if (text_width <= width) {
        ui_ipl_text_draw(STL_DEFAULT, ALIGN_LEFT, x, y, width, name);
        return;
    }
    shift = floorf(fmodf(time * 35.0f, text_width + 60.0f));
    rdpq_set_scissor(x, 0, x + width, DISPLAY_HEIGHT);
    for (int copy = 0; copy < 2; copy++) {
        rdpq_text_print(&(rdpq_textparms_t) { .style_id = STL_DEFAULT, .wrap = WRAP_NONE }, FNT_DEFAULT,
            x - shift + copy * (text_width + 60.0f), y, name);
    }
    rdpq_set_scissor(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT);
}

void menu_open_cheats (menu_t *menu, path_t *game, cheat_system_t system) {
    return_mode = menu->mode;
    snprintf(game_name, sizeof(game_name), "%s", path_last_get(game));
    char *dot = strrchr(game_name, '.');
    if (dot && dot != game_name) *dot = 0;
    cheat_list_load(path_get(game), system);
    menu->next_mode = MENU_MODE_CHEATS;
    sound_play_effect(SFX_ENTER);
}

static void switch_cheat (int index, bool on) {
    if (!cheat_list_switch(index, on)) message = "This change could not be saved to the SD card.\nIt still counts until you leave this page.";
}

static void process (menu_t *menu) {
    if (message) {
        if (menu->actions.enter || menu->actions.back) {
            message = NULL;
            sound_play_effect(SFX_ENTER);
        }
        return;
    }
    int count;
    cheat_t *cheats = cheat_list(&count);

    if (menu->actions.go_up || menu->actions.go_down || menu->actions.go_left || menu->actions.go_right) {
        bool page = menu->actions.go_left || menu->actions.go_right;
        int step = page ? (menu->actions.go_fast ? 100 : ROWS) : (menu->actions.go_fast ? 10 : 1);
        int target = at + (menu->actions.go_up || menu->actions.go_left ? -step : step);
        if (target >= count) target = count - 1;
        if (target < 0) target = 0;
        if (target != at) {
            at = target;
            selected_since = ui_ipl_time();
            sound_play_effect(SFX_CURSOR);
        }
    } else if (menu->actions.enter && count) {
        switch_cheat(at, !cheats[at].on);
        sound_play_effect(SFX_SETTING);
    } else if (menu->actions.options && cheat_list_on_count()) {
        for (int i = 0; i < count; i++) if (cheats[i].on) switch_cheat(i, false);
        sound_play_effect(SFX_SETTING);
    } else if (menu->actions.settings && count) {
        message = cheat_list_problem();
        if (message) {
            sound_play_effect(SFX_ERROR);
        } else {
            cheat_start = CHEAT_START_WITH;
            menu->next_mode = return_mode;
        }
    } else if (menu->actions.lz_context && !menu->actions.l_context) {
        cheat_start = CHEAT_START_WITHOUT;
        menu->next_mode = return_mode;
    } else if (menu->actions.back || menu->actions.l_context) {
        menu->next_mode = return_mode;
        sound_play_effect(SFX_EXIT);
    }
}

static void draw (surface_t *d) {
    const int left = VISIBLE_AREA_X0 + TEXT_MARGIN_HORIZONTAL;
    const int width = VISIBLE_AREA_WIDTH - (TEXT_MARGIN_HORIZONTAL * 2);
    const int name_x = left + (int) (52 * ui_ipl_aspect());
    const int name_width = VISIBLE_AREA_X1 - LIST_SCROLLBAR_WIDTH - TEXT_MARGIN_HORIZONTAL - name_x;
    int count, on = cheat_list_on_count();
    cheat_t *cheats = cheat_list(&count);

    rdpq_attach(d, NULL);
    ui_components_background_draw();
    ui_components_layout_draw();

    char line[160];
    ui_ipl_text_draw(STL_DEFAULT, ALIGN_LEFT, left, 48, width, game_name);
    if (count) snprintf(line, sizeof(line), "Cheats: %d of %d on", on, count);
    else snprintf(line, sizeof(line), "Cheats");
    ui_ipl_text_draw(on ? STL_GREEN : STL_GRAY, ALIGN_LEFT, left, 68, width, line);

    if (count) {
        int first = at - ROWS / 2;
        if (first > count - ROWS) first = count - ROWS;
        if (first < 0) first = 0;
        ui_components_scrollbar_draw(LIST_SCROLLBAR_X, ROW_Y - 14, LIST_SCROLLBAR_WIDTH, ROWS * ROW_HEIGHT, at, count, ROWS);
        ui_components_box_draw(FILE_LIST_HIGHLIGHT_X, ROW_Y - 14 + (at - first) * ROW_HEIGHT,
            FILE_LIST_HIGHLIGHT_X + FILE_LIST_HIGHLIGHT_WIDTH, ROW_Y - 14 + (at - first + 1) * ROW_HEIGHT, FILE_LIST_HIGHLIGHT_COLOR);
        for (int i = first; i < count && i < first + ROWS; i++) {
            int y = ROW_Y + (i - first) * ROW_HEIGHT;
            ui_ipl_text_draw(cheats[i].on ? STL_GREEN : STL_GRAY, ALIGN_LEFT, left, y, 48, cheats[i].on ? "On" : "Off");
            if (i == at) draw_selected_name(cheats[i].name, name_x, y, name_width);
            else ui_ipl_text_draw(STL_DEFAULT, ALIGN_LEFT, name_x, y, name_width, cheats[i].name);
        }
        ui_components_actions_bar_text_draw(STL_DEFAULT, ALIGN_LEFT, VALIGN_TOP,
            "^01START^00 Start with cheats\n^01Z^00 Start without cheats");
        ui_components_actions_bar_text_draw(STL_DEFAULT, ALIGN_RIGHT, VALIGN_TOP,
            "^01A^00 On/Off    ^01B^00 Back\n%s", on ? "^01R^00 All off" : " ");
    } else {
        ui_components_main_text_draw(STL_DEFAULT, ALIGN_LEFT, VALIGN_TOP,
            "\n\n\n\n"
            "There are no cheats for this game on the card.\n\n"
            "On a PC, open the card in Super64 Manager, pick the game\n"
            "and choose Get cheats.\n\n"
            "^%02XOr put a RetroArch cheat file next to the game yourself,\n"
            "with the same name but ending in .cht", STL_GRAY);
        ui_components_actions_bar_text_draw(STL_DEFAULT, ALIGN_LEFT, VALIGN_TOP, "^01B^00 Back    ^01Z^00 Start without cheats");
    }
    if (message) ui_components_messagebox_draw("%s\n\nA: OK", message);
    rdpq_detach_show();
}

void view_cheats_init (menu_t *menu) {
    (void) menu;
    at = 0;
    selected_since = ui_ipl_time();
    message = NULL;
}

void view_cheats_display (menu_t *menu, surface_t *display) {
    process(menu);
    draw(display);
}
