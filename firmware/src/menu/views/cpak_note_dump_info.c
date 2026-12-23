#include <stdbool.h>
#include <stdio.h>
#include <rdk.h>
#include "views.h"
#include "../sound.h"
#include "../fonts.h"
#include "utils/cpakfs_utils.h"

static char cpak_note_path[255];
static int16_t controller_selected;
static char failure_message_note[255];
static bool start_note_restore;

static bool restore_controller_pak_note(int controller) {
    snprintf(failure_message_note, sizeof(failure_message_note), " ");

    if (!has_cpak(controller)) {
        snprintf(failure_message_note, sizeof(failure_message_note), "No Controller Pak detected on controller %d!", controller + 1);
        return false;
    }

    char title[256];
    char filename_note[256];
    FILE *fSource, *fDestination;

    static cpakfs_stats_t cpakfs_stats; //to monitor free space

    extract_title_from_absolute_path(cpak_note_path, title, sizeof title);

    /* Always decode: the old code could not create backups for notes with FAT-invalid chars
     * so any usable legacy backup contains only FAT-safe chars and no %XX sequences.
     * A legacy note name that literally contains %XX (e.g. "save%2A") would be decoded
     * incorrectly; that is an accepted limitation without a separate metadata store. */
    char decoded_title[256];
    cpakfs_decode_fat_filename(decoded_title, title, sizeof(decoded_title));

    unmount_all_cpakfs();

    //mounting the CPAK:
    if (mount_cpakfs(controller) < 0){
        snprintf(failure_message_note, sizeof failure_message_note,
            "Failed to mount Controller Pak on controller %d!", controller + 1);
            return false;
    }
    
    cpakfs_get_stats(controller, &cpakfs_stats );

    //checking free space in the CPAK:
    int free_blocks = cpakfs_stats.pages.total - cpakfs_stats.pages.used;
    int free_notes = cpakfs_stats.notes.total - cpakfs_stats.notes.used;
    //debugf("Free blocks: %d blocks\n", free_blocks);
    //debugf("Free notes: %d notes\n", free_notes);

    if (free_notes <= 0) {
        snprintf(failure_message_note, sizeof(failure_message_note), "Not enough pages left on Controller Pak in controller %d!\n(Required: 1 / Available: 0)", controller + 1);
        cpakfs_unmount(controller);
        return false;
    }

    //debugf("Source filename: %s\n", cpak_note_path);

    //Opening the source file (the dump note file)
    fSource = fopen(cpak_note_path, "rb");
    if (fSource == NULL) {
        snprintf(failure_message_note, sizeof failure_message_note, "Failed to open source file: %s\n", cpak_note_path);
        cpakfs_unmount(controller);
        return false;
    }

    int size = get_block_size_from_fs_path(cpak_note_path);
    //debugf("Size in blocks: %d\n", size);

    if (size > free_blocks) {
        snprintf(failure_message_note, sizeof(failure_message_note), "Not enough space on Controller Pak in controller %d!\n(Required: %d / Available: %d)", controller + 1, size, free_blocks);
        fclose(fSource);
        cpakfs_unmount(controller);
        return false;
    }


    snprintf(filename_note, sizeof(filename_note), "%s%s", CPAK_MOUNT_ARRAY[controller], decoded_title);
    
    //debugf("Dest. filename: %s\n", filename_note);

    //Check if the file already exists, and if so, pick a unique name
    if (file_exists_full(filename_note)) {
        char unique_full[256];

        if (pick_unique_fullname_with_mount(CPAK_MOUNT_ARRAY[controller],
                                            decoded_title,
                                            unique_full, sizeof unique_full,
                                            file_exists_full) == 0)
        {
            snprintf(filename_note, sizeof(filename_note), "%s", unique_full);
            //debugf("File exists, new name picked: %s\n", filename_note);
        } else {
            cpakfs_unmount(controller);
            fclose(fSource);
            snprintf(failure_message_note, sizeof failure_message_note,
                     "Unable to pick a unique destination name for %s", title);
            return false;
        }
    }

    fDestination = fopen(filename_note, "wb");
    if (!fDestination) {
        fclose(fSource);
        cpakfs_unmount(controller);
        snprintf(failure_message_note, sizeof failure_message_note,
                 "Failed to open destination file: %s", filename_note);
        return false;
    }

    char buffer[4096];
    size_t bytesRead;

    while ((bytesRead = fread(buffer, 1, sizeof(buffer), fSource)) > 0) {
        size_t bytesWritten = fwrite(buffer, 1, bytesRead, fDestination);
        if (bytesWritten < bytesRead) {
            //debugf("Write error while copying to destination!\n");
            fclose(fSource);
            fclose(fDestination);
            cpakfs_unmount(controller);
            return false;
        }
    }

    fclose(fSource);
    fclose(fDestination);

    cpakfs_unmount(controller);

    snprintf(failure_message_note, sizeof(failure_message_note), "Copied to the pak in controller %d.", controller + 1);

    return true;
}

static bool finished;

static void process (menu_t *menu) {
    if (finished) {
        if (menu->actions.enter || menu->actions.back) {
            sound_play_effect(SFX_ENTER);
            menu->next_mode = menu->list_mode;
        }
        return;
    }
    if (menu->actions.go_left) {
        sound_play_effect(SFX_CURSOR);
        controller_selected = ((controller_selected - 1) + 4) % 4;
    } else if (menu->actions.go_right) {
        sound_play_effect(SFX_CURSOR);
        controller_selected = ((controller_selected + 1) + 4) % 4;
    } else if (menu->actions.back) {
        sound_play_effect(SFX_EXIT);
        menu->next_mode = menu->list_mode;
    } else if (menu->actions.enter) {
        sound_play_effect(SFX_ENTER);
        start_note_restore = true;
    }
}

static void draw (menu_t *menu, surface_t *d) {

    rdpq_attach(d, NULL);

    ui_components_background_draw();

    ui_components_layout_draw();

    ui_components_main_text_draw(STL_DEFAULT,
        ALIGN_CENTER, VALIGN_TOP,
        "Controller Pak dump:\n"
    );
    
    ui_components_main_text_draw(STL_GREEN,
        ALIGN_CENTER, VALIGN_TOP,
        "\n"
        "%s\n"
        "\n"
        "\n"
        "\n",
        cpak_note_path
    );

    if (start_note_restore) {
        ui_components_loader_draw(0, "Writing the note...");
        rdpq_detach_show();
        restore_controller_pak_note(controller_selected);
        start_note_restore = false;
        finished = true;
        return;
    }

    if (finished) {
        ui_components_messagebox_draw("%s\n\nA: OK", failure_message_note);
    } else {
        ui_components_messagebox_draw(
            "Copy this note to the pak in controller %d?\n"
            "Other notes on it are kept.\n\n"
            "A: Yes        B: No\n"
            "◀ Change controller ▶",
            controller_selected + 1
        );
    }

    rdpq_detach_show();
}

void view_controller_pak_note_dump_info_init (menu_t *menu) {

    path_t *path = path_clone_push(menu->browser.directory, menu->browser.entry->name);

    snprintf(cpak_note_path, sizeof(cpak_note_path), "%s", path_get(path));
    start_note_restore = false;
    finished = false;
    controller_selected = menu_cpak_port;
    snprintf(failure_message_note, sizeof(failure_message_note), "Could not write the note.");

    path_free(path);

}

void view_controller_pak_note_dump_info_display (menu_t *menu, surface_t *display) {
    process(menu);
    draw(menu, display);
}
