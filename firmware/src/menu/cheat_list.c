/**
 * @file cheat_list.c
 * @brief The cheats of one game: NAME.cht next to it, which of them are on, and putting them to work
 * @ingroup menu
 *
 * NAME.cht is RetroArch's format. Switching a cheat only overwrites its true/false in
 * place, so the rest of the file is never touched.
 *
 * Emulated games get their cheats in two ways. Codes that change the game itself are
 * written into the copy on the cart. Codes that change work memory go in a table just
 * below the game, and the emulator applies them on every frame.
 */

#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <fatfs/ff.h>
#include <rdk.h>

#include "../flashcart/flashcart.h"
#include "cheat_list.h"
#include "datel_codes.h"
#include "path.h"
#include "utils/fs.h"
#include "utils/utils.h"

#define MAX_CHEATS          (8000)
#define MAX_CHEATS_4MB      (1200)
#define MAX_NAME            (100)
#define MAX_LINE            (8192)
#define MAX_CODES           (512)       /* in one cheat, and in all N64 cheats together */
#define READ_SIZE           (KiB(16))
#define SCRATCH_OFFSET      (MiB(32))   /* the menu does not use this part of the cart, and games load over it */
#define TABLE_OFFSET        (0x1FF000)
#define TABLE_MAGIC         (0x53363443)    /* "S64C" */
#define TABLE_MAX           (255)

cheat_start_t cheat_start;

static cheat_t *cheats;
static int cheat_count, cheat_capacity;
static cheat_system_t game_system;
static path_t *cht_path, *datel_path;
static cheat_code_t codes[MAX_CODES];

void cheat_list_free (void) {
    for (int i = 0; i < cheat_count; i++) free(cheats[i].name);
    free(cheats);
    cheats = NULL;
    cheat_count = cheat_capacity = 0;
    path_free(cht_path);
    path_free(datel_path);
    cht_path = datel_path = NULL;
}

cheat_t *cheat_list (int *count) {
    *count = cheat_count;
    return cheats;
}

int cheat_list_on_count (void) {
    int n = 0;
    for (int i = 0; i < cheat_count; i++) n += cheats[i].on;
    return n;
}

static bool add (cheat_t *cheat, const char *name) {
    if (cheat_count >= (is_memory_expanded() ? MAX_CHEATS : MAX_CHEATS_4MB)) return false;
    if (cheat_count == cheat_capacity) {
        int capacity = cheat_capacity ? cheat_capacity * 2 : 64;
        cheat_t *grown = realloc(cheats, capacity * sizeof(cheat_t));
        if (!grown) return false;
        cheats = grown;
        cheat_capacity = capacity;
    }
    while (*name == ' ') name++;
    /* '^' and '$' choose colours and fonts when text is drawn, unless doubled. */
    char text[MAX_NAME * 2 + 1];
    int n = 0;
    for (const char *c = *name ? name : "(no name)"; *c && n < MAX_NAME * 2 - 1; c++) {
        if (*c == '^' || *c == '$') text[n++] = *c;
        text[n++] = (unsigned char) *c < ' ' ? ' ' : *c;
    }
    text[n] = 0;
    cheat->name = strdup(text);
    if (!cheat->name) return false;
    cheats[cheat_count++] = *cheat;
    return true;
}

/** `line` is `key = value`. Gives the value without quotes, and where it starts. */
static char *value_of (char *line, int *start) {
    char *v = strchr(line, '=');
    if (!v) return NULL;
    v++;
    while (*v == ' ' || *v == '\t') v++;
    char *end = v + strlen(v);
    while (end > v && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r')) end--;
    if (*v == '"') {
        v++;
        if (end > v && end[-1] == '"') end--;
    }
    *end = 0;
    *start = v - line;
    return v;
}

static void read_cht (void) {
    FIL file;
    if (f_open(&file, strip_fs_prefix(path_get(cht_path)), FA_READ) != FR_OK) return;

    /* These carts copy from the card to their own memory far quicker than to the console's. */
    uint32_t file_size = f_size(&file);
    bool on_cart = file_size > READ_SIZE && file_size < MiB(16)
        && flashcart_load_file(path_get(cht_path), SCRATCH_OFFSET, 0) == FLASHCART_OK;

    char *buffer = memalign(16, READ_SIZE), *line = malloc(MAX_LINE + 1);
    char name[MAX_NAME + 1] = "";
    cheat_t next = { .datel = -1 };
    int number = -1, length = 0;
    bool usable = false, more = true, too_long = false;
    uint32_t at = 0, line_at = 0;
    UINT got = 0, i = 0;

    while (buffer && line && more) {
        if (i == got) {
            i = 0;
            bool ok;
            if (on_cart) {
                got = file_size - at > READ_SIZE ? READ_SIZE : file_size - at;
                ok = got && flashcart_read_rom(SCRATCH_OFFSET + at, buffer, got) == FLASHCART_OK;
            } else {
                ok = f_read(&file, buffer, READ_SIZE, &got) == FR_OK && got;
            }
            if (!ok) {
                got = 0;
                more = false;
            }
        }
        char c = more ? buffer[i++] : '\n';
        if (more) at++;
        if (c != '\n') {
            if (length < MAX_LINE) line[length++] = c; else too_long = true;
            continue;
        }
        line[length] = 0;
        char *key = line, *p;
        while (*key == ' ' || *key == '\t') key++;
        if (!strncmp(key, "cheat", 5) && key[5] >= '0' && key[5] <= '9') {
            int n = strtol(key + 5, &p, 10);
            if (n != number) {
                if (usable && !add(&next, name)) { usable = false; break; }
                next = (cheat_t) { .datel = -1 };
                number = n;
                usable = false;
                name[0] = 0;
            }
            int start;
            char *value = value_of(line, &start);
            if (!value) {
            } else if (!strncmp(p, "_desc", 5)) {
                snprintf(name, sizeof(name), "%s", value);
            } else if (!strncmp(p, "_code", 5) && !too_long) {
                int count = cheat_codes_parse(game_system, value, codes, MAX_CODES);
                usable = count > 0;
                next.code_at = line_at + start;
                next.code_length = strlen(value);
                next.enabler = game_system == CHEAT_N64 && cheat_is_enabler(name, codes, count);
            } else if (!strncmp(p, "_enable", 7)) {
                next.on = !strcasecmp(value, "true") || !strcmp(value, "1");
                next.switch_at = line_at + start;
                next.switch_length = strlen(value) > 8 ? 0 : strlen(value);
            }
        }
        length = 0;
        too_long = false;
        line_at = at;
    }
    if (usable) add(&next, name);
    free(buffer);
    free(line);
    f_close(&file);
}

int cheat_list_load (const char *game, cheat_system_t which) {
    cheat_list_free();
    game_system = which;
    cht_path = path_create(game);
    path_ext_replace(cht_path, "cht");
    read_cht();

    if (which == CHEAT_N64) {
        /* A list made by hand in the menu's own editor. */
        path_t *rom = path_create(game);
        datel_path = path_create(game);
        path_ext_replace(datel_path, "datel");
        if (file_exists(path_get(datel_path)) && load_cheats_for_rom_path(rom)) {
            cheat_file_code_t *lines = get_cheat_codes();
            for (int i = 0; i < MAX_CHEAT_CODES; i++) {
                if (!lines[i].address) continue;
                char name[64];
                snprintf(name, sizeof(name), "%08lX %04X %s", lines[i].address, lines[i].value, lines[i].description);
                cheat_t cheat = { .datel = i, .on = lines[i].enabled };
                if (!add(&cheat, name)) break;
            }
        }
        path_free(rom);
    }

    /* The ones that are on go first, so they are easy to find again in a long list. */
    cheat_t *sorted = malloc((cheat_count + 1) * sizeof(cheat_t));
    if (sorted) {
        int n = 0;
        for (int pass = 1; pass >= 0; pass--)
            for (int i = 0; i < cheat_count; i++) if (cheats[i].on == pass) sorted[n++] = cheats[i];
        free(cheats);
        cheats = sorted;
        cheat_capacity = cheat_count + 1;
    }
    return cheat_count;
}

bool cheat_list_switch (int index, bool on) {
    cheat_t *cheat = &cheats[index];
    if (cheat->on == on) return true;
    cheat->on = on;
    if (cheat->datel >= 0) {
        get_cheat_codes()[cheat->datel].enabled = on;
        return save_cheats_to_file(path_get(datel_path));
    }
    if (!cheat->switch_at || !cheat->switch_length) return false;

    /* Same length as before, so nothing else in the file moves. */
    char text[9] = "        ";
    const char *word = on ? (cheat->switch_length >= 4 ? "true" : "1") : (cheat->switch_length >= 5 ? "false" : "0");
    memcpy(text, word, strlen(word));
    FIL file;
    UINT done = 0;
    if (f_open(&file, strip_fs_prefix(path_get(cht_path)), FA_READ | FA_WRITE) != FR_OK) return false;
    bool ok = f_lseek(&file, cheat->switch_at) == FR_OK
        && f_write(&file, text, cheat->switch_length, &done) == FR_OK && done == cheat->switch_length;
    return (f_close(&file) == FR_OK) && ok;
}

/** Decodes one cheat into `out`. */
static int decode (const cheat_t *cheat, FIL *file, cheat_code_t *out, int max) {
    if (cheat->datel >= 0) {
        cheat_file_code_t *line = &get_cheat_codes()[cheat->datel];
        if (max < 1) return 0;
        out[0] = (cheat_code_t) { .address = line->address, .value = line->value, .compare = -1 };
        return 1;
    }
    UINT got = 0;
    int count = 0;
    char *text = malloc(cheat->code_length + 1);
    if (text && f_lseek(file, cheat->code_at) == FR_OK && f_read(file, text, cheat->code_length, &got) == FR_OK) {
        text[got] = 0;
        count = cheat_codes_parse(game_system, text, out, max);
    }
    free(text);
    return count;
}

/** Decodes every cheat that is on into `codes`. Returns how many, or -1 if there are too many. */
static int decode_all (void) {
    FIL file;
    bool open = f_open(&file, strip_fs_prefix(path_get(cht_path)), FA_READ) == FR_OK;
    int count = 0, helper = -1;
    bool any = false, helped = false;
    for (int i = 0; i < cheat_count; i++) {
        if (cheats[i].on) {
            any = true;
            helped |= cheats[i].enabler;
        } else if (cheats[i].enabler && helper < 0) {
            helper = i;
        }
    }
    /* "Must be on" codes go first. */
    for (int pass = 0; pass < 2 && any; pass++) {
        for (int i = 0; i < cheat_count; i++) {
            bool wanted = cheats[i].on || (!helped && i == helper);
            if (!wanted || cheats[i].enabler != (pass == 0) || (cheats[i].datel < 0 && !open)) continue;
            int n = decode(&cheats[i], &file, codes + count, MAX_CODES - count);
            if (!n) {
                count = -1;
                goto done;
            }
            count += n;
        }
    }
done:
    if (open) f_close(&file);
    return count;
}

const char *cheat_list_problem (void) {
    if (game_system == CHEAT_N64 && !is_memory_expanded()) {
        return "N64 cheats need an Expansion Pak, and there is none in this console.";
    }
    if (!cheat_list_on_count()) return "No cheats are on yet.\nPick one and press A.";
    int count = decode_all(), ram = 0;
    for (int i = 0; i < count; i++) ram += !codes[i].rom;
    if (count < 0 || (game_system != CHEAT_N64 && ram > TABLE_MAX)) {
        return "That is too many cheats at once.\nTurn some of them off.";
    }
    return NULL;
}

/**
 * The engine gets in through the processor's watch register. Games made with later versions of
 * Nintendo's library clear that register as they start, which locks it out. "Must be on" codes
 * undo that, but few lists have one, so the instruction is looked for here:
 * mtc0 a0, WatchLo, in a tiny function of its own.
 */
static int find_watch_clears (uint32_t load_address, uint32_t *found, int max) {
    const uint32_t start = 0x1000, end = start + MiB(1), overlap = 16;
    uint32_t *block = memalign(16, READ_SIZE);
    int count = 0;
    for (uint32_t at = start; block && at < end && count < max; at += READ_SIZE - overlap) {
        uint32_t size = end - at < READ_SIZE ? end - at : READ_SIZE;
        if (flashcart_read_rom(at, block, size) != FLASHCART_OK) break;
        for (uint32_t i = 0; i + 4 <= size / 4 && count < max; i++) {
            if ((block[i] & 0xFFE0FFFF) != 0x40809000) continue;
            if (block[i + 1] != 0x03E00008 && block[i + 2] != 0x03E00008 && block[i + 3] != 0x03E00008) continue;
            uint32_t address = load_address + (at - start) + i * 4;
            if (!count || found[count - 1] != address) found[count++] = address;
        }
    }
    free(block);
    return count;
}

uint32_t *cheat_list_n64 (uint32_t load_address, bool uses_pak) {
    int count = decode_all();
    if (count <= 0) return NULL;
    uint32_t clears[4], *list = malloc((count + 4 + 2) * 2 * sizeof(uint32_t)), *out = list;
    if (!list) return NULL;
    int extra = find_watch_clears(load_address, clears, 4);
    for (int i = 0; i < extra; i++) {
        *out++ = 0xF1000000 | (clears[i] & 0x7FFFFF);   /* on start, make it do nothing */
        *out++ = 0x2400;
    }
    if (!uses_pak) {
        *out++ = 0xEE000000;
        *out++ = 0;
    }
    for (int i = 0; i < count; i++) {
        *out++ = codes[i].address;
        *out++ = codes[i].value;
    }
    *out++ = 0;
    *out++ = 0;
    return list;
}

/** Changes one byte of the game on the cart, if it holds what the code expects. */
static bool patch_byte (uint32_t offset, const cheat_code_t *code) {
    uint8_t pair[2] __attribute__((aligned(8)));
    if (flashcart_read_rom(offset & ~1, pair, 2) != FLASHCART_OK) return false;
    if (code->compare >= 0 && pair[offset & 1] != code->compare) return true;
    if (pair[offset & 1] == (uint8_t) code->value) return true;
    pair[offset & 1] = code->value;
    return flashcart_overwrite_rom(offset & ~1, pair, 2) == FLASHCART_OK;
}

bool cheat_list_apply (cheat_system_t which, uint32_t rom_offset, uint32_t rom_size, bool use) {
    static uint32_t table[2 + TABLE_MAX * 2] __attribute__((aligned(16)));
    int count = (use && which == game_system) ? decode_all() : 0, used = 0;
    bool ok = count >= 0;

    if (count > 0) {
        cheat_rom_t rom;
        uint32_t head_size = rom_size < KiB(64) ? rom_size & ~1 : KiB(64);
        uint8_t *head = malloc_uncached(KiB(64));
        ok = head && flashcart_read_rom(rom_offset, head, head_size) == FLASHCART_OK;
        if (ok) cheat_rom_identify(which, head, head_size, rom_size, &rom);
        if (head) free_uncached(head);
        for (int i = 0; i < count && ok; i++) {
            uint32_t at, step, end, address;
            if (codes[i].rom) {
                if (!cheat_rom_places(which, &rom, &codes[i], &at, &step, &end)) continue;
                for (; at < end && ok; at += step) ok = patch_byte(rom_offset + at, &codes[i]);
            } else if (cheat_ram_address(which, &codes[i], &address) && used < TABLE_MAX) {
                table[2 + used * 2] = address;
                table[3 + used * 2] = codes[i].value;
                used++;
            }
        }
    }
    table[0] = TABLE_MAGIC;
    table[1] = used;
    return flashcart_overwrite_rom(TABLE_OFFSET, table, (2 + used * 2) * sizeof(uint32_t)) == FLASHCART_OK && ok;
}
