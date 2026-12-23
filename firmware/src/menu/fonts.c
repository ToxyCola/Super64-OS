#include <rdk.h>

#include "fonts.h"
#include "utils/fs.h"


static rdpq_font_t *default_font;
static rdpq_font_t *title_font;

static void load_default_font (char *custom_font_path, bool wide) {
    char *font_path = wide ? "rom:/menu/fonts/S64WideRounded-Bold.font64" : "rom:/menu/fonts/S64Rounded-Bold.font64";

    if (custom_font_path != NULL && strlen(custom_font_path) > 0) {
        // Only check file_exists if custom_font_path is a valid filesystem path (not rom:/)
        if (strncmp(custom_font_path, "rom:/", 5) != 0 && file_exists(custom_font_path)) {
            font_path = custom_font_path;
        }
    }

    default_font = rdpq_font_load(font_path);

    rdpq_font_style(default_font, STL_DEFAULT, &((rdpq_fontstyle_t) { .color = RGBA32(0x2C, 0x31, 0x3A, 0xFF) }));
    rdpq_font_style(default_font, STL_GREEN, &((rdpq_fontstyle_t) { .color = RGBA32(0x0C, 0x86, 0x42, 0xFF) }));
    rdpq_font_style(default_font, STL_BLUE, &((rdpq_fontstyle_t) { .color = RGBA32(0x24, 0x4C, 0xC0, 0xFF) }));
    rdpq_font_style(default_font, STL_YELLOW, &((rdpq_fontstyle_t) { .color = RGBA32(0x24, 0x4C, 0xC0, 0xFF) }));
    rdpq_font_style(default_font, STL_ORANGE, &((rdpq_fontstyle_t) { .color = RGBA32(0xB8, 0x54, 0x08, 0xFF) }));
    rdpq_font_style(default_font, STL_RED, &((rdpq_fontstyle_t) { .color = RGBA32(0xD0, 0x24, 0x2C, 0xFF) }));
    rdpq_font_style(default_font, STL_GRAY, &((rdpq_fontstyle_t) { .color = RGBA32(0x84, 0x8C, 0x98, 0xFF) }));

    rdpq_text_register_font(FNT_DEFAULT, default_font);
}


void fonts_set_title_opacity (uint8_t alpha) {
    rdpq_font_style(title_font, 0, &((rdpq_fontstyle_t) { .color = RGBA32(0x24, 0x4C, 0xC0, alpha) }));
    rdpq_font_style(title_font, 1, &((rdpq_fontstyle_t) { .color = RGBA32(0xD8, 0x2C, 0x30, alpha) }));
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
