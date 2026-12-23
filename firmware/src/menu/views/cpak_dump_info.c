#include <stdbool.h>
#include <stdio.h>
#include <rdk.h>
#include "views.h"
#include "../sound.h"
#include "../fonts.h"
#include "utils/cpakfs_utils.h"


static char cpak_path[255];
static int16_t controller_selected;
static char failure_message[255];
static bool start_complete_restore;

#define CONTROLLERPAK_BANK_SIZE 32768

static bool restore_controller_pak(int controller) {
    snprintf(failure_message, sizeof(failure_message), " ");

    if (!has_cpak(controller)) {
        snprintf(failure_message, sizeof(failure_message), "No Controller Pak detected on controller %d!", controller + 1);
        return false;
    }

    cpakfs_unmount(controller);

    uint8_t *data = malloc(CONTROLLERPAK_BANK_SIZE);
    if (!data) {
        snprintf(failure_message, sizeof(failure_message), "Memory allocation failed!");
        return false;
    }

    FILE *fp = fopen(cpak_path, "rb");
    if (!fp) {
        snprintf(failure_message, sizeof(failure_message), "Failed to open file for reading!");
        free(data);
        return false;
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
        snprintf(failure_message, sizeof(failure_message), "Seek failed!");
        fclose(fp);
        free(data);
        return false;
    }
    long filesize = ftell(fp);
    if (filesize < 0) {
        snprintf(failure_message, sizeof(failure_message), "ftell failed!");
        fclose(fp);
        free(data);
        return false;
    }
    rewind(fp);

    int total_banks = (int)((filesize + CONTROLLERPAK_BANK_SIZE - 1) / CONTROLLERPAK_BANK_SIZE);

    int banks_on_device = cpak_probe_banks(controller);
    if (banks_on_device < 1) {
        snprintf(failure_message, sizeof(failure_message), "Cannot probe Controller Pak banks (err=%d)!", banks_on_device);
        fclose(fp);
        free(data);
        return false;
    }
    if (total_banks > banks_on_device) {
        snprintf(failure_message, sizeof(failure_message), "Dump file too large (%d banks) for controller (%d banks)!",
                total_banks, banks_on_device);
        fclose(fp);
        free(data);
        return false;
    }

    debugf("Restoring Controller Pak: %ld bytes (%d banks)\n", filesize, total_banks);

    for (int bank = 0; bank < total_banks; bank++) {
        size_t bytesRead = fread(data, 1, CONTROLLERPAK_BANK_SIZE, fp);
        if (bytesRead == 0 && ferror(fp)) {
            snprintf(failure_message, sizeof(failure_message), "Read error from dump file!");
            fclose(fp);
            free(data);
            return false;
        }
        if (bytesRead == 0 && feof(fp)) break; // empty trailing chunk (shouldn't happen)

        int written = cpak_write((joypad_port_t)controller, (uint8_t)bank, 0, data, bytesRead);
        if (written < 0) {
            snprintf(failure_message, sizeof(failure_message), "Failed to write bank %d to Controller Pak! errno=%d", bank, written);
            fclose(fp);
            free(data);
            return false;
        }
        if ((size_t)written != bytesRead) {
            snprintf(failure_message, sizeof(failure_message), "Short write on bank %d: wrote %d / %zu bytes", bank, written, bytesRead);
            fclose(fp);
            free(data);
            return false;
        }
    }

    fclose(fp);
    free(data);

    snprintf(failure_message, sizeof(failure_message), "Copied to the pak in controller %d.", controller + 1);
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
        start_complete_restore = true;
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
        "\n",
        cpak_path
    );
    if (start_complete_restore) {
        ui_components_loader_draw(0, "Writing Controller Pak...");
        rdpq_detach_show();
        restore_controller_pak(controller_selected);
        start_complete_restore = false;
        finished = true;
        return;
    }

    if (finished) {
        ui_components_messagebox_draw("%s\n\nA: OK", failure_message);
    } else {
        ui_components_messagebox_draw(
            "Copy this backup to the pak in controller %d?\n"
            "Everything on that pak will be replaced.\n\n"
            "A: Yes        B: No\n"
            "◀ Change controller ▶",
            controller_selected + 1
        );
    }

    rdpq_detach_show();
}

void view_controller_pak_dump_info_init (menu_t *menu) {

    path_t *path = path_clone_push(menu->browser.directory, menu->browser.entry->name);

    snprintf(cpak_path, sizeof(cpak_path), "%s", path_get(path));
    start_complete_restore = false;
    finished = false;
    controller_selected = menu_cpak_port;
    snprintf(failure_message, sizeof(failure_message), " ");

    path_free(path);
}

void view_controller_pak_dump_info_display (menu_t *menu, surface_t *display) {
    process(menu);
    draw(menu, display);
}
