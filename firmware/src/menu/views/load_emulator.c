#include <libcart/cart.h>
#include <string.h>
#include "../cart_load.h"
#include "../art.h"
#include "../bookkeeping.h"
#include "../fonts.h"
#include "../ui_components/constants.h"
#include "../ui_components/ipl.h"
#include "boot/boot.h"
#include "utils/fs.h"
#include "../sound.h"
#include "views.h"


static const char *emu_nes_rom_extensions[] = { "nes", NULL };
static const char *emu_snes_rom_extensions[] = { "sfc", "smc", NULL };
static const char *emu_gameboy_rom_extensions[] = { "gb", NULL };
static const char *emu_gameboy_color_rom_extensions[] = { "gbc", NULL };
static const char *emu_sega_8bit_rom_extensions[] = { "sms", "gg", "sg", NULL };
static const char *emu_fairchild_channelf_rom_extensions[] = { "chf", NULL };
static const char *emu_sinclair_zxspectrum_rom_extensions[] = { "rzx", NULL };
static const char *emu_microsoft_msx_rom_extensions[] = { "mx1", "mx2", NULL};
static const char *emu_dev_rom_extensions[] = { "emu", NULL};


static cart_load_emu_type_t emu_type;
static bool with_cheats, cheats_found;

/** False for the systems that have no cheats here. */
static bool cheat_system (cheat_system_t *system) {
    switch (emu_type) {
        case CART_LOAD_EMU_TYPE_NES: *system = CHEAT_NES; return true;
        case CART_LOAD_EMU_TYPE_SNES: *system = CHEAT_SNES; return true;
        case CART_LOAD_EMU_TYPE_GAMEBOY:
        case CART_LOAD_EMU_TYPE_GAMEBOY_COLOR: *system = CHEAT_GB; return true;
        default: return false;
    }
}

static char *format_emulator_name (cart_load_emu_type_t emulator_info) {
    switch (emulator_info) {
        case CART_LOAD_EMU_TYPE_NES:
            return "Nintendo Entertainment System";
        case CART_LOAD_EMU_TYPE_SNES:
            return "Super Nintendo";
        case CART_LOAD_EMU_TYPE_GAMEBOY:
            return "Game Boy";
        case CART_LOAD_EMU_TYPE_GAMEBOY_COLOR:
            return "Game Boy Color";
        case CART_LOAD_EMU_TYPE_SEGA_GENERIC_8BIT:
            return "SEGA 8bit system";
        case CART_LOAD_EMU_TYPE_FAIRCHILD_CHANNELF:
            return "Fairchild Channel F";
        case CART_LOAD_EMU_TYPE_SINCLAIR_ZXSPECTRUM:
            return "Sinclair ZX Spectrum";
        case CART_LOAD_EMU_TYPE_MICROSOFT_MSX:
            return "Microsoft MSX";
        case CART_LOAD_EMU_TYPE_DEV:
            return "Development Emulator";
        default:
            return "Unknown";
    }
}


static void process (menu_t *menu) {
    cheat_system_t system;
    if (menu->actions.enter) {
        with_cheats = false;
        menu->load_pending.emulator_file = true;
    } else if (menu->actions.back) {
        sound_play_effect(SFX_EXIT);
        menu->next_mode = menu->list_mode;
    } else if (menu->actions.l_context && cheat_system(&system)) {
        path_t *path = path_clone_push(menu->browser.directory, menu->browser.entry->name);
        menu_open_cheats(menu, path, system);
        path_free(path);
    }
}

static bool emulator_keeps_saves (void) {
    return emu_type != CART_LOAD_EMU_TYPE_SEGA_GENERIC_8BIT && emu_type != CART_LOAD_EMU_TYPE_DEV;
}

static const char *controls_help (void) {
    switch (emu_type) {
        case CART_LOAD_EMU_TYPE_SNES:
            return "A, B, X, Y are the C buttons\nSelect is B, Start is A\nSTART opens the emulator's own settings";
        case CART_LOAD_EMU_TYPE_GAMEBOY:
        case CART_LOAD_EMU_TYPE_GAMEBOY_COLOR:
            return "To keep your progress: save in the game,\nthen press C-down, then RESET.\n\nSelect is Z, Start is START\nC-up (hold) goes back to the C-down moment\nC-left opens the emulator's own settings\nC-right fast forwards";
        case CART_LOAD_EMU_TYPE_NES:
            return "To keep your progress: save in the game,\npress L and R together, choose Save, then RESET.\n\nA and B work as on the NES\nSelect is Z, Start is START";
        default:
            return "";
    }
}

static void draw (menu_t *menu, surface_t *d) {
    rdpq_attach(d, NULL);

    ui_components_background_draw();
    ui_components_layout_draw();

    const int left = VISIBLE_AREA_X0 + TEXT_MARGIN_HORIZONTAL;
    const int width = VISIBLE_AREA_WIDTH - (TEXT_MARGIN_HORIZONTAL * 2);
    char name[256];
    snprintf(name, sizeof(name), "%s", menu->browser.entry->name);
    char *extension = strrchr(name, '.');
    if (extension && extension != name) *extension = 0;

    ui_ipl_text_draw(STL_DEFAULT, ALIGN_LEFT, left, 48, width, name);
    ui_ipl_text_draw(STL_GRAY, ALIGN_LEFT, left, 68, width, format_emulator_name(emu_type));

    ui_components_main_text_draw(STL_DEFAULT, ALIGN_LEFT, VALIGN_TOP, "\n\n\n\n%s", controls_help());

    art_draw();

    ui_components_actions_bar_text_draw(
        STL_DEFAULT, ALIGN_LEFT, VALIGN_TOP,
        "^01A^00 Play    ^01B^00 Back"
    );
    cheat_system_t system;
    if (cheat_system(&system)) {
        ui_components_actions_bar_text_draw(
            STL_DEFAULT, ALIGN_RIGHT, VALIGN_TOP,
            cheats_found ? "^01L^00 Cheats" : "^01L^00 ^%02XCheats^00", STL_GRAY
        );
    }

    rdpq_detach_show();
}

static void draw_progress (float progress) {
    surface_t *d = (progress >= 1.0f) ? display_get() : display_try_get();

    if (d) {
        rdpq_attach(d, NULL);
        ui_ipl_loading_draw(progress, "Loading...",
            cart_type == CART_ED && (emu_type == CART_LOAD_EMU_TYPE_GAMEBOY || emu_type == CART_LOAD_EMU_TYPE_GAMEBOY_COLOR)
                ? "To keep your save: C-down, then RESET, then power off" :
            cart_type == CART_ED && emu_type == CART_LOAD_EMU_TYPE_NES
                ? "To keep your save: L + R, Save, then RESET, then power off" :
            (cart_type == CART_ED && emulator_keeps_saves()) ? "Press RESET before turning the power off to keep your save" : NULL);
        rdpq_detach_show();
    }
}

static void load (menu_t *menu) {
    cart_load_err_t err = cart_load_emulator(menu, emu_type, with_cheats, draw_progress);

    if (err != CART_LOAD_OK) {
        menu_show_error(menu, cart_load_convert_error_message(err));
        return;
    }

    path_t *path = path_clone_push(menu->browser.directory, menu->browser.entry->name);
    bookkeeping_history_add(&menu->bookkeeping, path, NULL, BOOKKEEPING_TYPE_EMULATED);
    path_free(path);

    menu->next_mode = MENU_MODE_BOOT;
    menu->boot_params->device_type = BOOT_DEVICE_TYPE_ROM;
    menu->boot_params->tv_type = BOOT_TV_TYPE_PASSTHROUGH;
    menu->boot_params->detect_cic_seed = true;
    menu->boot_params->cheat_list = NULL;
    menu->boot_params->clear_rdram = false;
}


void view_load_emulator_init (menu_t *menu) {
    menu->load_pending.emulator_file = false;

    path_t *path = path_clone_push(menu->browser.directory, menu->browser.entry->name);

    if (file_has_extensions(path_get(path), emu_nes_rom_extensions)) {
        emu_type = CART_LOAD_EMU_TYPE_NES;
    } else if (file_has_extensions(path_get(path), emu_snes_rom_extensions)) {
        emu_type = CART_LOAD_EMU_TYPE_SNES;
    } else if (file_has_extensions(path_get(path), emu_gameboy_rom_extensions)) {
        emu_type = CART_LOAD_EMU_TYPE_GAMEBOY;
    } else if (file_has_extensions(path_get(path), emu_gameboy_color_rom_extensions)) {
        emu_type = CART_LOAD_EMU_TYPE_GAMEBOY_COLOR;
    } else if (file_has_extensions(path_get(path), emu_sega_8bit_rom_extensions)) {
        emu_type = CART_LOAD_EMU_TYPE_SEGA_GENERIC_8BIT;
    } else if (file_has_extensions(path_get(path), emu_fairchild_channelf_rom_extensions)) {
        emu_type = CART_LOAD_EMU_TYPE_FAIRCHILD_CHANNELF;
    } else if (file_has_extensions(path_get(path), emu_sinclair_zxspectrum_rom_extensions)) {
        emu_type = CART_LOAD_EMU_TYPE_SINCLAIR_ZXSPECTRUM;
    } else if (file_has_extensions(path_get(path), emu_microsoft_msx_rom_extensions)) {
        emu_type = CART_LOAD_EMU_TYPE_MICROSOFT_MSX;
    } else if (file_has_extensions(path_get(path), emu_dev_rom_extensions)) {
        emu_type = CART_LOAD_EMU_TYPE_DEV;
    } else {
        menu_show_error(menu, "Unsupported ROM");
    }
    art_select(menu->storage_prefix, path_get(path));

    path_t *cht = path_clone(path);
    path_ext_replace(cht, "cht");
    cheats_found = file_exists(path_get(cht));
    path_free(cht);

    /* Back from the Cheats page with a choice made. */
    with_cheats = cheat_start == CHEAT_START_WITH;
    if (cheat_start != CHEAT_START_NONE) menu->load_pending.emulator_file = true;
    cheat_start = CHEAT_START_NONE;

    path_free(path);
}

void view_load_emulator_display (menu_t *menu, surface_t *display) {
    process(menu);

    draw(menu, display);
    art_poll();

    if (menu->load_pending.emulator_file) {
        menu->load_pending.emulator_file = false;
        load(menu);
    }
}
