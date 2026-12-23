/**
 * @file saves.c
 * @brief Game saves on the SD card, and Controller Pak backups
 * @ingroup view
 *
 * Next to NAME.sav the menu keeps up to two more files: NAME.sav.bak is the save from
 * before the last change, and NAME.sav.backup is one the player made on purpose.
 */

#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <fatfs/ff.h>

#include "../art.h"
#include "../fonts.h"
#include "../library.h"
#include "../sound.h"
#include "../ui_components/constants.h"
#include "../ui_components/ipl.h"
#include "utils/fs.h"
#include "utils/utils.h"
#include "views.h"

#define PAK_FOLDER      "/cpak_saves"
#define NOTE_FOLDER     "/cpak_saves/notes"
#define MAX_PAKS        (200)
#define PATH_SIZE       (560)

typedef enum { ASK_NONE, ASK_BACKUP, ASK_RESTORE_BACKUP, ASK_RESTORE_PREVIOUS, ASK_DELETE, ASK_DELETE_PAK } ask_t;

static bool paks;               /* false = game saves, true = pak backups */
static int row[2];
static entry_t *save_entries, *pak_entries;
static int save_count, pak_count;
static ask_t ask, chosen;
static const char *message;

static const char *tab_names[] = { "Game saves", "Pak 1", "Pak 2", "Pak 3", "Pak 4", "Pak backups" };

void menu_saves_tabs_draw (int tab) {
    ui_components_tabs_draw(tab_names, 6, tab, 96.0f);
}

/** 0 = game saves, 1-4 = Controller Paks, 5 = pak backups; wraps around. */
void menu_go_saves_tab (menu_t *menu, int tab) {
    tab = (tab + 6) % 6;
    if (tab >= 1 && tab <= 4) {
        menu_cpak_port = tab - 1;
        menu->next_mode = MENU_MODE_CONTROLLER_PAKFS;
        return;
    }
    paks = (tab == 5);
    menu->next_mode = MENU_MODE_SAVES;
}

int menu_cpak_port;

static void entries_free (entry_t **list, int *count) {
    for (int i = 0; i < *count; i++) free((*list)[i].name);
    free(*list);
    *list = NULL;
    *count = 0;
}

static void saves_build (void) {
    int count;
    library_save_t *saves = library_saves(&count);
    entries_free(&save_entries, &save_count);
    save_entries = calloc(count + 1, sizeof(entry_t));
    if (!save_entries) return;
    for (int i = 0; i < count; i++) {
        if (!saves[i].flags) continue;
        char *name = strdup(file_basename(saves[i].path));
        if (!name) break;
        char *dot = strrchr(name, '.');
        if (dot) *dot = 0;
        save_entries[save_count++] = (entry_t) { .name = name, .type = ENTRY_TYPE_ARCHIVED, .size = saves[i].size, .index = i };
    }
    if (row[0] >= save_count) row[0] = save_count ? save_count - 1 : 0;
}

static void pak_folder_read (const char *folder, bool notes) {
    static const char *whole[] = { "pak", "mpk", NULL }, *single[] = { "paknote", "mpkn", NULL };
    DIR dir;
    FILINFO *info = malloc(sizeof(FILINFO));
    if (!info) return;
    if (f_opendir(&dir, folder) == FR_OK) {
        while (pak_count < MAX_PAKS && f_readdir(&dir, info) == FR_OK && info->fname[0]) {
            if ((info->fattrib & AM_DIR) || info->fname[0] == '.') continue;
            if (!file_has_extensions(info->fname, notes ? single : whole)) continue;
            char *name = strdup(info->fname);
            if (!name) break;
            pak_entries[pak_count++] = (entry_t) { .name = name, .type = ENTRY_TYPE_ARCHIVED, .size = info->fsize, .index = notes };
        }
        f_closedir(&dir);
    }
    free(info);
}

static int compare_entry (const void *a, const void *b) {
    const entry_t *x = a, *y = b;
    return x->index != y->index ? x->index - y->index : strcasecmp(x->name, y->name);
}

static void paks_build (void) {
    entries_free(&pak_entries, &pak_count);
    pak_entries = calloc(MAX_PAKS, sizeof(entry_t));
    if (!pak_entries) return;
    pak_folder_read(PAK_FOLDER, false);
    pak_folder_read(NOTE_FOLDER, true);
    qsort(pak_entries, pak_count, sizeof(entry_t), compare_entry);
    if (row[1] >= pak_count) row[1] = pak_count ? pak_count - 1 : 0;
}

static library_save_t *current_save (void) {
    int count;
    library_save_t *saves = library_saves(&count);
    return (!paks && save_count) ? &saves[save_entries[row[0]].index] : NULL;
}

static bool copy_file (const char *from, const char *to) {
    FIL in, out;
    UINT done = 0;
    bool ok = false;
    if (f_open(&in, from, FA_READ) != FR_OK) return false;
    size_t size = f_size(&in);
    uint8_t *data = (size && size <= KiB(256)) ? memalign(16, size) : NULL;
    if (data && f_read(&in, data, size, &done) == FR_OK && done == size && f_open(&out, to, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK) {
        ok = f_write(&out, data, size, &done) == FR_OK && done == size;
        ok = (f_close(&out) == FR_OK) && ok;
        if (!ok) f_unlink(to);
    }
    f_close(&in);
    free(data);
    return ok;
}

static void draw_busy (surface_t *d) {
    rdpq_attach(d, NULL);
    ui_components_background_draw();
    ui_ipl_text_draw(STL_GREEN, ALIGN_CENTER, VISIBLE_AREA_X0, 236, VISIBLE_AREA_WIDTH, "Working...");
    ui_ipl_text_draw(STL_GRAY, ALIGN_CENTER, VISIBLE_AREA_X0, 258, VISIBLE_AREA_WIDTH, "Don't turn the power off");
    rdpq_detach_show();
}

/* Every step keeps the old file until the new one is safely in place. */
static void run (ask_t what) {
    char bak[PATH_SIZE], backup[PATH_SIZE], temp[PATH_SIZE];
    bool ok = true;

    if (what == ASK_DELETE_PAK) {
        entry_t *e = &pak_entries[row[1]];
        snprintf(temp, sizeof(temp), "%s/%s", e->index ? NOTE_FOLDER : PAK_FOLDER, e->name);
        message = f_unlink(temp) == FR_OK ? "Deleted." : "Could not delete that file.";
        paks_build();
        return;
    }

    library_save_t *s = current_save();
    if (!s) return;
    snprintf(bak, sizeof(bak), "%s.bak", s->path);
    snprintf(backup, sizeof(backup), "%s.backup", s->path);
    snprintf(temp, sizeof(temp), "%s.new", s->path);
    f_unlink(temp);

    switch (what) {
        case ASK_BACKUP:
            ok = copy_file(s->path, temp);
            if (ok) {
                f_unlink(backup);
                ok = f_rename(temp, backup) == FR_OK;
            }
            if (ok) s->flags |= LIBRARY_SAVE_BACKUP;
            message = ok ? "Backup made." : "Could not make the backup.";
            break;
        case ASK_RESTORE_BACKUP:
            ok = copy_file(backup, temp);
            if (ok && (s->flags & LIBRARY_SAVE_MAIN)) {
                f_unlink(bak);
                ok = f_rename(s->path, bak) == FR_OK;
                if (ok) s->flags = (s->flags & ~LIBRARY_SAVE_MAIN) | LIBRARY_SAVE_PREVIOUS;
            }
            if (ok) ok = f_rename(temp, s->path) == FR_OK;
            if (ok) s->flags |= LIBRARY_SAVE_MAIN;
            message = ok ? "Backup restored." : "Could not restore the backup.";
            break;
        case ASK_RESTORE_PREVIOUS:
            if (s->flags & LIBRARY_SAVE_MAIN) {
                /* Swap the two, so doing it again undoes it. */
                ok = f_rename(s->path, temp) == FR_OK;
                if (ok && f_rename(bak, s->path) != FR_OK) {
                    f_rename(temp, s->path);
                    ok = false;
                }
                if (ok) ok = f_rename(temp, bak) == FR_OK;
            } else {
                ok = f_rename(bak, s->path) == FR_OK;
                if (ok) s->flags = (s->flags & ~LIBRARY_SAVE_PREVIOUS) | LIBRARY_SAVE_MAIN;
            }
            message = ok ? "Earlier save restored." : "Could not restore the earlier save.";
            break;
        case ASK_DELETE:
            if (s->flags & LIBRARY_SAVE_MAIN) {
                f_unlink(bak);
                ok = f_rename(s->path, bak) == FR_OK;
                if (ok) s->flags = (s->flags & ~LIBRARY_SAVE_MAIN) | LIBRARY_SAVE_PREVIOUS;
                message = ok ? "Save deleted. Restore earlier save brings it back." : "Could not delete the save.";
            } else {
                if (s->flags & LIBRARY_SAVE_PREVIOUS) ok = f_unlink(bak) == FR_OK;
                if (s->flags & LIBRARY_SAVE_BACKUP) ok = (f_unlink(backup) == FR_OK) && ok;
                if (ok) s->flags = 0;
                message = ok ? "Deleted for good." : "Could not delete the save.";
            }
            break;
        default:
            break;
    }
    f_unlink(temp);
    saves_build();
}

static void ask_for (menu_t *menu, void *arg) {
    ask_t what = (ask_t) (uintptr_t) arg;
    library_save_t *s = current_save();
    if (what != ASK_DELETE_PAK) {
        if (!s) return;
        if (what == ASK_BACKUP && !(s->flags & LIBRARY_SAVE_MAIN)) { message = "This save was deleted. Restore it first."; return; }
        if (what == ASK_RESTORE_BACKUP && !(s->flags & LIBRARY_SAVE_BACKUP)) { message = "There is no backup of this save yet."; return; }
        if (what == ASK_RESTORE_PREVIOUS && !(s->flags & LIBRARY_SAVE_PREVIOUS)) { message = "There is no earlier save to go back to."; return; }
    }
    ask = what;
}

static component_context_menu_t save_menu = { .list = {
    { .text = "Back up", .action = ask_for, .arg = (void *) ASK_BACKUP },
    { .text = "Restore backup", .action = ask_for, .arg = (void *) ASK_RESTORE_BACKUP },
    { .text = "Restore earlier save", .action = ask_for, .arg = (void *) ASK_RESTORE_PREVIOUS },
    { .text = "Delete", .action = ask_for, .arg = (void *) ASK_DELETE },
    COMPONENT_CONTEXT_MENU_LIST_END,
} };

static void open_pak (menu_t *menu, void *arg) {
    entry_t *e = &pak_entries[row[1]];
    char path[PATH_SIZE];
    snprintf(path, sizeof(path), "%s/%s", e->index ? NOTE_FOLDER : PAK_FOLDER, e->name);
    menu_open_file(menu, path, e->index ? MENU_MODE_CONTROLLER_PAK_DUMP_NOTE_INFO : MENU_MODE_CONTROLLER_PAK_DUMP_INFO);
}

static component_context_menu_t pak_menu = { .list = {
    { .text = "Copy to a Controller Pak", .action = open_pak },
    { .text = "Delete", .action = ask_for, .arg = (void *) ASK_DELETE_PAK },
    COMPONENT_CONTEXT_MENU_LIST_END,
} };

static void process (menu_t *menu) {
    if (message) {
        if (menu->actions.enter || menu->actions.back) {
            message = NULL;
            sound_play_effect(SFX_ENTER);
        }
        return;
    }
    if (ask != ASK_NONE) {
        if (menu->actions.enter) {
            chosen = ask;
            ask = ASK_NONE;
            sound_play_effect(SFX_ENTER);
        } else if (menu->actions.back) {
            ask = ASK_NONE;
            sound_play_effect(SFX_EXIT);
        }
        return;
    }
    component_context_menu_t *options = paks ? &pak_menu : &save_menu;
    if (ui_components_context_menu_process(menu, options)) return;

    int count = paks ? pak_count : save_count, *at = &row[paks];
    if (menu->actions.go_up || menu->actions.go_down) {
        int step = menu->actions.go_fast ? 10 : 1, target = *at + (menu->actions.go_up ? -step : step);
        if (target < 0) target = 0;
        if (target >= count) target = count - 1;
        if (count && target != *at) {
            *at = target;
            sound_play_effect(SFX_CURSOR);
        }
    } else if (menu->actions.go_left || menu->actions.go_right) {
        menu_go_saves_tab(menu, (paks ? 5 : 0) + (menu->actions.go_right ? 1 : -1));
        if (menu->next_mode == MENU_MODE_SAVES) {
            if (paks) paks_build(); else saves_build();
        }
        sound_play_effect(SFX_CURSOR);
    } else if (count && (menu->actions.enter || menu->actions.options)) {
        ui_components_context_menu_show(options);
        sound_play_effect(SFX_SETTING);
    } else if (menu->actions.back) {
        menu->next_mode = MENU_MODE_PREMENU;
        sound_play_effect(SFX_EXIT);
    }
}

static void draw_question (void) {
    const char *name = paks ? pak_entries[row[1]].name : save_entries[row[0]].name;
    const char *text = "";
    library_save_t *s = current_save();
    switch (ask) {
        case ASK_BACKUP: text = (s->flags & LIBRARY_SAVE_BACKUP) ? "Replace the backup with the save as it is now?" : "Back up this save?"; break;
        case ASK_RESTORE_BACKUP: text = "Go back to the backup?\nThe save as it is now is kept as the earlier save."; break;
        case ASK_RESTORE_PREVIOUS: text = "Go back to the earlier save?\nDoing it again undoes it."; break;
        case ASK_DELETE: text = (s->flags & LIBRARY_SAVE_MAIN) ? "Delete this save?\nIt can still be brought back afterwards."
                                                               : "Delete what is left of this save?\nThis cannot be undone."; break;
        case ASK_DELETE_PAK: text = "Delete this pak backup?\nThis cannot be undone."; break;
        default: break;
    }
    ui_components_messagebox_draw("%s\n\n%s\n\nA: Yes        B: No", name, text);
}

static void draw (menu_t *menu, surface_t *d) {
    entry_t *list = paks ? pak_entries : save_entries;
    int count = paks ? pak_count : save_count, at = row[paks];

    rdpq_attach(d, NULL);
    ui_components_background_draw();
    menu_saves_tabs_draw(paks ? 5 : 0);
    ui_components_layout_draw_tabbed();

    library_save_t *s = current_save();
    const char *game = s ? library_game_for_save(s->path) : NULL;
    bool art = art_available(menu->storage_prefix);
    if (art) {
        art_select(menu->storage_prefix, game);
        if (count && !paks) ui_components_file_list_set_margin(ART_SIZE * ui_ipl_aspect() + 20);
    }
    ui_components_file_list_draw(list, count, count ? at : -1, LIST_ENTRIES, false, NULL,
        paks ? "No Controller Pak backups yet. Open a Pak tab to make one." : "No saves yet. They appear here after you play.");
    ui_components_file_list_set_margin(0);
    if (art && !paks) art_draw();

    char about[96] = "";
    if (s) {
        snprintf(about, sizeof(about), "%s%s%s", (s->flags & LIBRARY_SAVE_MAIN) ? "" : "Deleted",
            (s->flags & LIBRARY_SAVE_BACKUP) ? ((s->flags & LIBRARY_SAVE_MAIN) ? "Backed up" : ", backup kept") : "",
            (s->flags & LIBRARY_SAVE_PREVIOUS) ? ((s->flags & ~LIBRARY_SAVE_PREVIOUS) == LIBRARY_SAVE_MAIN ? "Earlier save kept" : ", earlier save kept") : "");
    } else if (paks && count) {
        snprintf(about, sizeof(about), "%s", list[at].index ? "One game's note" : "Whole Controller Pak");
    }
    ui_components_actions_bar_text_draw(STL_DEFAULT, ALIGN_LEFT, VALIGN_TOP,
        "%s^01B^00 Back\n^%02X%s", count ? "^01A^00 Choose    " : "", STL_GRAY, about);
    char position[32] = "";
    if (count) snprintf(position, sizeof(position), "%d / %d", at + 1, count);
    ui_components_actions_bar_text_draw(STL_GRAY, ALIGN_RIGHT, VALIGN_TOP, "%s", position);

    ui_components_context_menu_draw(paks ? &pak_menu : &save_menu);
    if (message) ui_components_messagebox_draw("%s\n\nA: OK", message);
    else if (ask != ASK_NONE) draw_question();
    rdpq_detach_show();
}

void view_saves_init (menu_t *menu) {
    menu->list_mode = MENU_MODE_SAVES;
    ask = chosen = ASK_NONE;
    message = NULL;
    ui_components_context_menu_init(&save_menu);
    ui_components_context_menu_init(&pak_menu);
    menu_library_scan(menu);
    if (paks) paks_build(); else saves_build();
}

void view_saves_display (menu_t *menu, surface_t *display) {
    process(menu);
    if (chosen != ASK_NONE) {
        draw_busy(display);
        run(chosen);
        chosen = ASK_NONE;
        return;
    }
    draw(menu, display);
    if (menu->next_mode == MENU_MODE_SAVES) art_poll();
}
