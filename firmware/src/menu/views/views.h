/**
 * @file views.h
 * @brief Declarations for all menu view modules and their display/init functions.
 * @ingroup menu
 *
 * This header provides prototypes for all view initialization and display routines used in the menu system.
 */

#ifndef VIEWS_H__
#define VIEWS_H__

#include "../cheat_list.h"
#include "../ui_components.h"
#include "../menu_state.h"

/**
 * @addtogroup view
 * @{
 * @brief Menu view modules and their interface functions.
 */

/**
 * @brief Initialize the startup view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_startup_init(menu_t *menu);

/**
 * @brief Display the startup view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_startup_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the browser view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_browser_init(menu_t *menu);

/**
 * @brief Display the browser view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_browser_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the file info view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_file_info_init(menu_t *menu);

/**
 * @brief Display the file info view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_file_info_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the system info view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_system_info_init(menu_t *menu);

/**
 * @brief Display the system info view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_system_info_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the image viewer view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_image_viewer_init(menu_t *menu);

/**
 * @brief Display the image viewer view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_image_viewer_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the text viewer view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_text_viewer_init(menu_t *menu);

/**
 * @brief Display the text viewer view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_text_viewer_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the music player view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_music_player_init(menu_t *menu);

/**
 * @brief Display the music player view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_music_player_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the credits view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_credits_init(menu_t *menu);

/**
 * @brief Display the credits view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_credits_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the settings view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_settings_init(menu_t *menu);

/** @brief Tabs along the top, in order. */
enum {
    MENU_TAB_N64,
    MENU_TAB_NES,
    MENU_TAB_SNES,
    MENU_TAB_GB,
    MENU_TAB_RECENT,
    MENU_TAB_FAVORITES,
    MENU_TAB_FILES,
    MENU_TAB_COUNT,
};

/** @brief Switch to a tab; wraps around at both ends. */
void menu_go_tab(menu_t *menu, int tab);

/** @brief The game lists, at the tab used last; and the homebrew list, which has no tabs. */
void menu_go_games(menu_t *menu);
void menu_go_homebrew(menu_t *menu);

/** @brief Look through the card once per power-on, showing progress. */
void menu_library_scan(menu_t *menu);

/** @brief Start menu with four tiles. */
void view_premenu_init(menu_t *menu);
void view_premenu_display(menu_t *menu, surface_t *display);

/** @brief Saves section: tabs 0 = game saves, 1-4 = Controller Paks, 5 = pak backups. */
void view_saves_init(menu_t *menu);
void view_saves_display(menu_t *menu, surface_t *display);
void menu_saves_tabs_draw(int tab);
void menu_go_saves_tab(menu_t *menu, int tab);
extern int menu_cpak_port;

/** @brief Open any file on the card in a given view. */
void menu_open_file(menu_t *menu, const char *path, menu_mode_t mode);

/** @brief Open the page for a game given its full path, picking an emulator by file type. */
void menu_open_game(menu_t *menu, const char *path);

/** @brief The menu behind START, shared by every list. */
component_context_menu_t *browser_settings_menu(void);

/** @brief N64 / NES / SNES / GB tabs and the homebrew list. */
void view_library_init(menu_t *menu);
void view_library_display(menu_t *menu, surface_t *display);

/** @brief Startup / idle screen. */
void view_home_init(menu_t *menu);
void view_home_display(menu_t *menu, surface_t *display);

/**
 * @brief Display the settings view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_settings_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the RTC view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_rtc_init(menu_t *menu);

/**
 * @brief Display the RTC view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_rtc_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the Controller Pak FS manager view.
 * @param menu Pointer to the menu structure.
 */
void view_controller_pakfs_init(menu_t *menu);
/**
 * @brief Display the Controller Pak FS manager view.
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_controller_pakfs_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the Controller Pak dump info view.
 * @param menu Pointer to the menu structure.
 */
void view_controller_pak_dump_info_init(menu_t *menu);
/**
 * @brief Display the Controller Pak dump info view.
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_controller_pak_dump_info_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the Controller Pak note dump info view.
 * @param menu Pointer to the menu structure.
 */
void view_controller_pak_note_dump_info_init(menu_t *menu);
/**
 * @brief Display the Controller Pak note dump info view.
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_controller_pak_note_dump_info_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the flashcart info view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_flashcart_info_init(menu_t *menu);

/**
 * @brief Display the flashcart info view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_flashcart_info_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the load ROM view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_load_rom_init(menu_t *menu);

/**
 * @brief Display the load ROM view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_load_rom_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the load ROM patch view.
 */
void view_load_rom_patch_init(menu_t *menu);

/**
 * @brief Display the load ROM patch view.
 */
void view_load_rom_patch_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the load disk view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_load_disk_init(menu_t *menu);

/**
 * @brief Display the load disk view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_load_disk_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the load emulator view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_load_emulator_init(menu_t *menu);

/**
 * @brief Display the load emulator view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_load_emulator_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the error view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_error_init(menu_t *menu);

/**
 * @brief Display the error view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_error_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the fault view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_fault_init(menu_t *menu);

/**
 * @brief Display the fault view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_fault_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the favorite view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_favorite_init(menu_t *menu);

/**
 * @brief Display the favorite view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_favorite_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the history view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_history_init(menu_t *menu);

/**
 * @brief Display the history view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_history_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the cheats editor view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_datel_code_editor_init(menu_t *menu);

/**
 * @brief Display the cheats editor view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_datel_code_editor_display(menu_t *menu, surface_t *display);

/**
 * @brief Initialize the archive browser view.
 *
 * @param menu Pointer to the menu structure.
 */
void view_extract_file_init(menu_t *menu);

/**
 * @brief Display the archive browser view.
 *
 * @param menu Pointer to the menu structure.
 * @param display Pointer to the display surface.
 */
void view_extract_file_display(menu_t *menu, surface_t *display);

/** One game's cheats, with the choice to start it with or without them. */
void view_cheats_init (menu_t *menu);
void view_cheats_display (menu_t *menu, surface_t *display);
/** Opens it from a game's page, which it returns to. */
void menu_open_cheats (menu_t *menu, path_t *game, cheat_system_t system);

/**
 * @brief Show an error message in the menu.
 *
 * @param menu Pointer to the menu structure.
 * @param error_message Error message to be displayed.
 */
void menu_show_error(menu_t *menu, char *error_message);

/** @} */ /* view */

#endif // VIEWS_H__
