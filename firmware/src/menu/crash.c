/**
 * @file crash.c
 * @brief Crash screen in the menu's own style
 * @ingroup menu
 *
 * Takes over from the SDK's crash screens (see the --wrap options in the Makefile).
 * Everything is drawn by the CPU straight into memory with interrupts off, because the
 * graphics chip or the heap may be what broke. If this code crashes too, the SDK's own
 * screen is shown instead.
 */

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <rdk.h>

#include "crash_font.h"

#define W               (640)
#define H               (480)
#define LEFT            (40)
#define RIGHT           (W - 40)
#define LINE            (19)
#define MAX_FRAMES      (32)

#ifndef MENU_VERSION
#define MENU_VERSION "?"
#endif

typedef enum { BODY, TITLE } font_t;

enum { PAPER = 0xF0F0F0, INK = 0x2C313A, QUIET = 0x6C7480, BLUE = 0x244CC0, RED = 0xD82C30, GREEN = 0x12964C, PANEL = 0xFFFFFF, EDGE = 0xC4CCD4 };

/* From the SDK; not in its public headers. */
void __exception_dump_gpr (exception_t *ex, void (*cb)(void *arg, const char *regname, char *value), void *arg);
void vi_write_end_forced (void);
joypad_inputs_t joypad_read_n64_inputs (joypad_port_t port);
void __real___inspector_exception (exception_t *ex) __attribute__((noreturn));
void __real___rsp_crash (const char *file, int line, const char *func, const char *msg, ...) __attribute__((noreturn));

static surface_t fb;
static int crashing;
static char headline[96], detail[400], place[200];
static char calls[MAX_FRAMES][120];
static int call_count;
static struct { char name[12], value[20]; } registers[48];
static int register_count;

/* ---- drawing */

static uint16_t pack (uint32_t rgb) {
    return ((rgb >> 19) & 31) << 11 | ((rgb >> 11) & 31) << 6 | ((rgb >> 3) & 31) << 1 | 1;
}

static void box (int x0, int y0, int x1, int y1, uint32_t rgb) {
    uint16_t c = pack(rgb);
    for (int y = y0; y < y1; y++) {
        uint16_t *p = (uint16_t *) fb.buffer + y * W;
        for (int x = x0; x < x1; x++) p[x] = c;
    }
}

static int advance (font_t font, char c) {
    if (c < 32 || c > 126) c = '?';
    return font == TITLE ? title_glyphs[c - 32].advance : body_glyphs[c - 32].advance;
}

static int text_width (font_t font, const char *text, int length) {
    int w = 0;
    for (int i = 0; i < length && text[i]; i++) w += advance(font, text[i]);
    return w;
}

static int glyph (font_t font, int x, int y, char c, uint32_t rgb) {
    if (c < 32 || c > 126) c = '?';
    const uint8_t *pixels = font == TITLE ? title_pixels + title_glyphs[c - 32].at : body_pixels + body_glyphs[c - 32].at;
    int width = font == TITLE ? title_glyphs[c - 32].width : body_glyphs[c - 32].width;
    int height = font == TITLE ? title_height : body_height;
    int r = (rgb >> 19) & 31, g = (rgb >> 11) & 31, b = (rgb >> 3) & 31;
    for (int j = 0, i = 0; j < height; j++) {
        for (int k = 0; k < width; k++, i++) {
            int a = (i & 1) ? pixels[i >> 1] & 15 : pixels[i >> 1] >> 4, px = x + k - 1, py = y + j;
            if (!a || px < 0 || px >= W || py < 0 || py >= H) continue;
            uint16_t *p = (uint16_t *) fb.buffer + py * W + px;
            int R = *p >> 11, G = (*p >> 6) & 31, B = (*p >> 1) & 31;
            *p = (R + (r - R) * a / 15) << 11 | (G + (g - G) * a / 15) << 6 | (B + (b - B) * a / 15) << 1 | 1;
        }
    }
    return advance(font, c);
}

static int text (font_t font, int x, int y, uint32_t rgb, const char *s) {
    for (; *s; s++) x += glyph(font, x, y, *s, rgb);
    return x;
}

/* Wraps at spaces, or anywhere if a word is too long. Returns the y below the last line. */
static int paragraph (int x, int y, int width, int max_lines, uint32_t rgb, const char *s) {
    for (int line = 0; *s && line < max_lines; line++, y += LINE) {
        int fit = 0, space = 0;
        for (int w = 0; s[fit] && s[fit] != '\n'; fit++) {
            w += advance(BODY, s[fit]);
            if (w > width) break;
            if (s[fit] == ' ') space = fit;
        }
        int end = (s[fit] && s[fit] != '\n' && space) ? space : fit;
        for (int i = 0, at = x; i < end; i++) at += glyph(BODY, at, y, s[i], rgb);
        s += end;
        while (*s == ' ' || *s == '\n') s++;
    }
    return y;
}

static void page_draw (int page) {
    static const uint32_t steel[2] = { 0xCDD1D6, 0x9CA1A8 };
    box(0, 0, W, H, PAPER);
    for (int y = 0; y < 68; y++) {
        int k = y * 255 / 67;
        int v = ((steel[0] & 255) * (255 - k) + (steel[1] & 255) * k) / 255;
        box(0, y, W, y + 1, (v - 8) << 16 | (v - 4) << 8 | v);
    }
    box(0, 68, W, 70, QUIET);
    int x = text(TITLE, LEFT, 26, BLUE, "SUPER ");
    text(TITLE, x, 26, RED, "64");
    const char *version = "Menu " MENU_VERSION;
    text(BODY, RIGHT - text_width(BODY, version, 99), 36, INK, version);

    int y = 84;
    if (page == 0) {
        text(TITLE, LEFT, y, INK, "The menu ran into a problem");
        y += 36;
        text(BODY, LEFT, y, QUIET, "Press RESET to start again.");
        y += 28;

        box(LEFT - 8, y, RIGHT + 8, y + 116, EDGE);
        box(LEFT - 6, y + 2, RIGHT + 6, y + 114, PANEL);
        box(LEFT - 8, y, LEFT - 2, y + 116, RED);
        text(BODY, LEFT + 6, y + 6, RED, headline);
        int below = paragraph(LEFT + 6, y + 6 + LINE, RIGHT - LEFT - 12, 3, INK, detail);
        paragraph(LEFT + 6, below, RIGHT - LEFT - 12, 1, QUIET, place);
        y += 126;

        text(BODY, LEFT, y, GREEN, "Leading up to it");
        y += LINE + 1;
        for (int i = 0; i < call_count && y < 406; i++, y += LINE) paragraph(LEFT, y, RIGHT - LEFT, 1, INK, calls[i]);
        if (!call_count) text(BODY, LEFT, y, QUIET, "Not available");
    } else {
        text(TITLE, LEFT, y, INK, "Technical details");
        y += 38;
        int rows = (register_count + 2) / 3;
        for (int i = 0; i < register_count; i++) {
            int cx = LEFT + (i / rows) * 190, cy = y + (i % rows) * LINE;
            if (cy > 420) continue;
            text(BODY, cx, cy, GREEN, registers[i].name);
            /* Fixed-width digits, so the columns line up. */
            int at = cx + 88;
            for (const char *c = registers[i].value; *c; c++, at += 9) glyph(BODY, at, cy, *c, INK);
        }
    }

    box(LEFT - 8, 430, RIGHT + 8, 432, EDGE);
    text(BODY, LEFT, 437, QUIET, "A photo of this screen helps to fix it");
    const char *other = page ? "Back" : "Technical details";
    x = RIGHT - text_width(BODY, other, 99);
    text(BODY, x, 437, INK, other);
    text(BODY, x - 18, 437, GREEN, "A");
    data_cache_hit_writeback(fb.buffer, W * H * 2);
}

/* ---- gathering */

static const char *short_path (const char *path) {
    const char *src = strstr(path, "src/");
    return src ? src + 4 : path;
}

static void backtrace_read (const char *after) {
    void *frames[MAX_FRAMES];
    int n = backtrace(frames, MAX_FRAMES);
    bool found = false;

    /* First pass finds the marker; without one, everything is shown. */
    void look (void *arg, backtrace_frame_t *f) {
        if (f->func && strstr(f->func, after)) found = true;
    }
    backtrace_symbols_cb(frames, n, 0, look, NULL);

    bool passed = !found;
    void add (void *arg, backtrace_frame_t *f) {
        bool marker = f->func && strstr(f->func, after);
        if (!passed || marker) {
            passed |= marker;
            return;
        }
        if (call_count >= MAX_FRAMES || !f->func) return;
        if (f->source_line > 0) snprintf(calls[call_count++], sizeof(calls[0]), "%s   %s:%d", f->func, short_path(f->source_file), f->source_line);
        else snprintf(calls[call_count++], sizeof(calls[0]), "%s   %08lX", f->func, (unsigned long) f->addr);
    }
    backtrace_symbols_cb(frames, n, 0, add, NULL);
}

static void register_add (const char *name, const char *value) {
    if (register_count >= (int) (sizeof(registers) / sizeof(registers[0]))) return;
    snprintf(registers[register_count].name, sizeof(registers[0].name), "%s", name);
    /* Addresses fill the low half; the high half only repeats the sign, and spaces are for looks. */
    char packed[24];
    size_t length = 0;
    for (const char *c = value; *c && length < sizeof(packed) - 1; c++) if (*c != ' ') packed[length++] = *c;
    packed[length] = 0;
    snprintf(registers[register_count++].value, sizeof(registers[0].value), "%.8s", length > 8 ? packed + length - 8 : packed);
}

static void register_hex (const char *name, uint32_t value) {
    char hex[12];
    snprintf(hex, sizeof(hex), "%08lX", (unsigned long) value);
    register_add(name, hex);
}

/* Stop both graphics processors: they could still be drawing into memory about to be reused. */
static void graphics_stop (void) {
    volatile uint32_t *sp_status = (volatile uint32_t *) 0xA4040010, *dp_status = (volatile uint32_t *) 0xA410000C;
    *sp_status = 1 << 1;
    for (int i = 0; i < 100000 && !(*sp_status & 1); i++) { }
    *dp_status = 1 << 3;
}

static void screen_open (void) {
    vi_write_end_forced();
    display_close();
    vi_init();
    vi_reset();
    disable_interrupts();
    fb = surface_alloc(FMT_RGBA16, W, H);
    if (!fb.buffer) {
        /* No memory left. Borrow the top of it, below the stack. */
        fb = surface_make_linear((void *) (0x80000000 + get_memory_size() - 64 * 1024 - W * H * 2), FMT_RGBA16, W, H);
    }
    vi_set_interlaced(true);
}

static void __attribute__((noreturn)) screen_run (void) {
    int page = 0;
    bool held = true;
    page_draw(page);
    while (1) {
        vi_show(&fb);
        /* With interrupts off this also does the per-field work that interlacing needs. */
        vi_wait_vblank();
        bool down = false;
        for (int i = 0; i < 4; i++) {
            joypad_buttons_t b = joypad_read_n64_inputs(i).btn;
            down |= b.a || b.r || b.l || b.z;
        }
        if (down && !held) page_draw(page ^= 1);
        held = down;
    }
}

/* ---- entry points */

void __wrap___inspector_exception (exception_t *ex) {
    if (crashing++) __real___inspector_exception(ex);
    disable_interrupts();
    graphics_stop();
    uint32_t pc = (uint32_t) ex->regs->epc + ((ex->regs->cr & C0_CAUSE_BD) ? 4 : 0);
    snprintf(headline, sizeof(headline), "The console's processor hit an error");
    uint32_t bad = (uint32_t) C0_BADVADDR();
    bool address = ex->code == EXCEPTION_CODE_LOAD_I_ADDRESS_ERROR || ex->code == EXCEPTION_CODE_STORE_ADDRESS_ERROR ||
                   ex->code == EXCEPTION_CODE_TLB_LOAD_I_MISS || ex->code == EXCEPTION_CODE_TLB_STORE_MISS || ex->code == EXCEPTION_CODE_TLB_MODIFICATION;
    if (address) snprintf(detail, sizeof(detail), "%s (address %08lX)", ex->info, (unsigned long) bad);
    else snprintf(detail, sizeof(detail), "%s", ex->info);
    snprintf(place, sizeof(place), "At %08lX", (unsigned long) pc);
    register_hex("PC", pc);
    void add (void *arg, const char *name, char *value) { register_add(name, value); }
    __exception_dump_gpr(ex, add, NULL);
    screen_open();
    /* Show what is known before reading the call list, in case that fails as well. */
    page_draw(0);
    vi_show(&fb);
    vi_wait_vblank();
    backtrace_read("<EXCEPTION HANDLER>");
    if (call_count) snprintf(place, sizeof(place), "In %s", calls[0]);
    screen_run();
}

void __wrap___inspector_assertion (const char *failed, const char *msg, va_list args) {
    if (crashing++) abort();
    disable_interrupts();
    graphics_stop();
    snprintf(headline, sizeof(headline), "A safety check failed");
    if (msg) {
        vsnprintf(detail, sizeof(detail), msg, args);
        snprintf(place, sizeof(place), "Check: %s", failed);
    } else {
        snprintf(detail, sizeof(detail), "%s", failed);
    }
    screen_open();
    backtrace_read("debug_assert_func");
    register_hex("SP status", *(volatile uint32_t *) 0xA4040010);
    register_hex("DP status", *(volatile uint32_t *) 0xA410000C);
    register_hex("Memory", get_memory_size());
    screen_run();
}

void __wrap___rsp_crash (const char *file, int line, const char *func, const char *msg, ...) {
    static const char *sp_names[8] = { "SP mem", "SP dram", "SP read", "SP write", "SP status", "SP full", "SP busy", "SP sem" };
    static const char *dp_names[8] = { "DP start", "DP end", "DP now", "DP status", "DP clock", "DP buffer", "DP pipe", "DP tmem" };
    volatile uint32_t *sp = (volatile uint32_t *) 0xA4040000, *dp = (volatile uint32_t *) 0xA4100000;
    if (crashing++) abort();
    disable_interrupts();

    /* These change by themselves, so read them first. */
    uint32_t sp_values[7], dp_values[8];
    for (int i = 0; i < 7; i++) sp_values[i] = sp[i];
    for (int i = 0; i < 8; i++) dp_values[i] = dp[i];
    graphics_stop();
    uint32_t pc = *(volatile uint32_t *) 0xA4080000;

    snprintf(headline, sizeof(headline), "The console's graphics chip stopped responding");
    if (msg) {
        va_list args;
        va_start(args, msg);
        vsnprintf(detail, sizeof(detail), msg, args);
        va_end(args);
    }
    snprintf(place, sizeof(place), "In %s   %s:%d", func, short_path(file), line);
    register_hex("SP PC", pc & 0xFFF);
    for (int i = 0; i < 7; i++) register_hex(sp_names[i], sp_values[i]);
    for (int i = 0; i < 8; i++) register_hex(dp_names[i], dp_values[i]);
    screen_open();
    backtrace_read("__rsp_crash");
    screen_run();
}
