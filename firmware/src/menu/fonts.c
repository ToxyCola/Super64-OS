#include <rdk.h>

#include "fonts.h"
#include "ui_components/constants.h"
#include "utils/fs.h"


static rdpq_font_t *default_font;
static rdpq_font_t *title_font;

void fonts_update_colours (void) {
    /* Normal, then dark mode. */
    static const uint32_t colours[][3] = {
        { STL_DEFAULT, 0x2C313AFF, 0xFFFFFFFF },
        { STL_GREEN,   0x0C8642FF, 0xFFCE7AFF },    /* buttons and headings: a warm gold at night */
        { STL_BLUE,    0x244CC0FF, 0xA8CCFFFF },
        { STL_YELLOW,  0x244CC0FF, 0xFFE58CFF },
        { STL_ORANGE,  0xB85408FF, 0xFFC890FF },
        { STL_RED,     0xD0242CFF, 0xFFC8C0FF },
        { STL_GRAY,    0x848C98FF, 0xCBBCE0FF },
    };
    if (!default_font) return;
    for (size_t i = 0; i < sizeof(colours) / sizeof(colours[0]); i++) {
        rdpq_font_style(default_font, colours[i][0], &((rdpq_fontstyle_t) { .color = color_from_packed32(colours[i][ui_night ? 2 : 1]) }));
    }
}

static void load_default_font (char *custom_font_path, bool wide) {
    char *font_path = wide ? "rom:/menu/fonts/S64WideRounded-Bold.font64" : "rom:/menu/fonts/S64Rounded-Bold.font64";

    if (custom_font_path != NULL && strlen(custom_font_path) > 0) {
        // Only check file_exists if custom_font_path is a valid filesystem path (not rom:/)
        if (strncmp(custom_font_path, "rom:/", 5) != 0 && file_exists(custom_font_path)) {
            font_path = custom_font_path;
        }
    }

    default_font = rdpq_font_load(font_path);

    fonts_update_colours();
    rdpq_text_register_font(FNT_DEFAULT, default_font);
}


void fonts_set_title_opacity (uint8_t alpha) {
    rdpq_font_style(title_font, 0, &((rdpq_fontstyle_t) { .color = ui_night ? RGBA32(0xFF, 0xFF, 0xFF, alpha) : RGBA32(0x24, 0x4C, 0xC0, alpha) }));
    rdpq_font_style(title_font, 1, &((rdpq_fontstyle_t) { .color = ui_night ? RGBA32(0xFF, 0x9A, 0x40, alpha) : RGBA32(0xD8, 0x2C, 0x30, alpha) }));
}

static bool wide_loaded;

static void load_fonts (char *custom_font_path, bool wide) {
    title_font = rdpq_font_load(wide ? "rom:/menu/fonts/S64WideTitle.font64" : "rom:/menu/fonts/S64Title.font64");
    fonts_set_title_opacity(0xFF);
    rdpq_text_register_font(FNT_TITLE, title_font);
    load_default_font(custom_font_path, wide);
    wide_loaded = wide;
}

void fonts_set_widescreen (bool enabled) {
    if (enabled == wide_loaded) return;
    rspq_wait();
    rdpq_text_unregister_font(FNT_TITLE);
    rdpq_text_unregister_font(FNT_DEFAULT);
    rdpq_font_free(title_font);
    rdpq_font_free(default_font);
    load_fonts(NULL, enabled);
}

void fonts_init (char *custom_font_path) {
    load_fonts(custom_font_path, false);
}
