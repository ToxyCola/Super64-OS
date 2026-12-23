/**
 * @file cheat_codes.c
 * @brief Decodes Game Genie, GameShark, Action Replay and plain codes for every system
 * @ingroup menu
 */

#include <ctype.h>
#include <string.h>
#include <strings.h>

#include "cheat_codes.h"

static int hex_digit (char c) {
    if (c >= '0' && c <= '9') return c - '0';
    c = toupper((unsigned char) c);
    return (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
}

/** Exactly `digits` hex digits, moving the text on. */
static bool hex (const char **text, int digits, uint32_t *out) {
    uint32_t value = 0;
    for (int i = 0; i < digits; i++) {
        int d = hex_digit((*text)[i]);
        if (d < 0) return false;
        value = (value << 4) | d;
    }
    *text += digits;
    *out = value;
    return true;
}

static int hex_length (const char *text) {
    int n = 0;
    while (hex_digit(text[n]) >= 0) n++;
    return n;
}

static bool nes_genie (const char *t, int length, cheat_code_t *c) {
    static const char letters[] = "APZLGITYEOXUKSVN";
    int n[8];
    for (int i = 0; i < length; i++) {
        const char *p = strchr(letters, toupper((unsigned char) t[i]));
        if (!p || !*p) return false;
        n[i] = p - letters;
    }
    c->address = 0x8000 | ((n[3] & 7) << 12) | ((n[5] & 7) << 8) | ((n[4] & 8) << 8)
        | ((n[2] & 7) << 4) | ((n[1] & 8) << 4) | (n[4] & 7) | (n[3] & 8);
    int low = ((n[1] & 7) << 4) | ((n[0] & 8) << 4) | (n[0] & 7);
    c->value = low | (n[length - 1] & 8);
    if (length == 8) c->compare = ((n[7] & 7) << 4) | ((n[6] & 8) << 4) | (n[6] & 7) | (n[5] & 8);
    return true;
}

static bool parse_nes (const char *t, cheat_code_t *c) {
    int length = strlen(t);
    uint32_t address, value, compare;
    if (strchr(t, ':')) {
        const char *p = t;
        if (!hex(&p, 4, &address)) return false;
        if (*p == '?') {
            p++;
            if (!hex(&p, 2, &compare)) return false;
            c->compare = compare;
        }
        if (*p++ != ':' || !hex(&p, 2, &value) || *p) return false;
        c->address = address;
        c->value = value;
    } else if ((length != 6 && length != 8) || !nes_genie(t, length, c)) {
        return false;
    }
    c->rom = c->address >= 0x8000;
    return true;
}

static bool parse_snes (const char *t, cheat_code_t *c) {
    uint32_t a, v;
    const char *p = t;
    if (strlen(t) == 9 && t[4] == '-') {
        static const char letters[] = "DF4709156BC8A23E";
        uint32_t code = 0;
        for (int i = 0; i < 9; i++) {
            if (i == 4) continue;
            const char *q = strchr(letters, toupper((unsigned char) t[i]));
            if (!q || !*q) return false;
            code = (code << 4) | (q - letters);
        }
        v = code >> 24;
        a = ((code & 0x003C00) << 10) | ((code & 0x00003C) << 14) | ((code & 0xF00000) >> 8) | ((code & 0x000003) << 10)
            | ((code & 0x00C000) >> 6) | ((code & 0x0F0000) >> 12) | ((code & 0x0003C0) >> 6);
    } else {
        if (!hex(&p, 6, &a)) return false;
        if (*p == ':') p++;
        if (!hex(&p, 2, &v) || *p) return false;
    }
    c->address = a;
    c->value = v;
    int bank = (a >> 16) & 0x7F;
    bool low = (a & 0xFFFF) < 0x8000;
    if ((a >> 17) == 0x3F || (bank < 0x40 && (a & 0xFFFF) < 0x2000)) return true;   /* 7E, 7F and its mirror */
    if (bank < 0x40 && low) return false;                                           /* hardware registers, save memory */
    if (bank >= 0x70 && low) return false;                                          /* save memory */
    c->rom = true;
    return true;
}

static bool parse_gb (const char *t, cheat_code_t *c) {
    const char *p = t;
    uint32_t a, b, g;
    int length = strlen(t);
    if (length == 7 || length == 11) {
        if (t[3] != '-' || !hex(&p, 3, &a)) return false;
        p++;
        if (!hex(&p, 3, &b)) return false;
        c->value = a >> 4;
        c->address = (((b & 15) << 12) | ((a & 15) << 8) | (b >> 4)) ^ 0xF000;
        if (length == 11) {
            if (*p++ != '-' || !hex(&p, 3, &g)) return false;
            g = ((g >> 4) & 0xF0) | (g & 15);
            c->compare = (((g >> 2) | (g << 6)) & 0xFF) ^ 0xBA;
        }
        c->rom = true;
        return c->address < 0x8000;
    }
    if (length != 8 || !hex(&p, 8, &a)) return false;
    int type = a >> 24, address = ((a & 0xFF) << 8) | ((a >> 8) & 0xFF);
    int bank = 0;
    if (type >= 0x90 && type <= 0x97) bank = type & 7;
    else if (type > 1 && type != 0x80) return false;
    if (address >= 0xE000 && address < 0xFE00) address -= 0x2000;
    c->address = (bank << 16) | address;
    c->value = (a >> 16) & 0xFF;
    uint32_t unused;
    return cheat_ram_address(CHEAT_GB, c, &unused);
}

/** Codes a real GameShark needs its button for (88/89...) are left out, as is anything else the engine skips. */
static bool n64_known (uint32_t address) {
    switch (address >> 24) {
        case 0x80: case 0x81: case 0xA0: case 0xA1:
        case 0xD0: case 0xD1: case 0xD2: case 0xD3:
        case 0x50: case 0xF0: case 0xF1:
        case 0xCC: case 0xDE: case 0xEE: case 0xFF:
            return true;
        default:
            return false;
    }
}

static int parse_n64 (const char *text, cheat_code_t *out, int max) {
    int count = 0;
    for (;;) {
        while (*text && !isalnum((unsigned char) *text)) text++;
        if (!*text) break;
        uint32_t address, value;
        if (count == max || hex_length(text) != 8 || !hex(&text, 8, &address)) return 0;
        while (*text == ' ') text++;
        if (hex_length(text) == 8) {
            if (!hex(&text, 8, &value) || (address >> 24) != 0xDE) return 0;
        } else if (hex_length(text) != 4 || isalnum((unsigned char) text[4]) || !hex(&text, 4, &value)) {
            return 0;
        }
        if (!n64_known(address)) return 0;
        out[count++] = (cheat_code_t) { .address = address, .value = value, .compare = -1 };
    }
    /* "If" and "repeat" lines act on the line after them, so one can't be last. */
    if (count) {
        int last = out[count - 1].address >> 24;
        if (last == 0x50 || (last >= 0xD0 && last <= 0xD3)) return 0;
    }
    return count;
}

int cheat_codes_parse (cheat_system_t system, const char *text, cheat_code_t *out, int max) {
    if (system == CHEAT_N64) return parse_n64(text, out, max);

    int count = 0;
    while (*text) {
        char part[16];
        int length = strcspn(text, "+; \t");
        if (length) {
            if (length >= (int) sizeof(part) || count == max) return 0;
            memcpy(part, text, length);
            part[length] = 0;
            cheat_code_t c = { .compare = -1 };
            bool ok = system == CHEAT_NES ? parse_nes(part, &c) : system == CHEAT_SNES ? parse_snes(part, &c) : parse_gb(part, &c);
            if (!ok) return 0;
            uint32_t unused;
            if (!c.rom && !cheat_ram_address(system, &c, &unused)) return 0;
            out[count++] = c;
        }
        text += length;
        while (*text && strchr("+; \t", *text)) text++;
    }
    return count;
}

static bool contains (const char *text, const char *word) {
    int n = strlen(word);
    for (; *text; text++) if (!strncasecmp(text, word, n)) return true;
    return false;
}

bool cheat_is_enabler (const char *description, const cheat_code_t *codes, int count) {
    if (!count) return false;
    for (int i = 0; i < count; i++) {
        switch (codes[i].address >> 24) {
            case 0xF0: case 0xF1: case 0xDE: case 0xEE: case 0xFF: case 0xCC: break;
            default: return false;
        }
    }
    return contains(description, "enable code") || contains(description, "master code") || contains(description, "must be on")
        || contains(description, "(M)");
}

/* The same test sodium64 makes, so both agree on where the game's code is. */
static bool snes_header (const uint8_t *h) {
    int check = (h[0x1E] << 8 | h[0x1F]) ^ (h[0x1C] << 8 | h[0x1D]);
    return check == 0xFFFF && memcmp(h + 0x20, h + 0x3C, 4) != 0;
}

void cheat_rom_identify (cheat_system_t system, const uint8_t *head, uint32_t head_size, uint32_t file_size, cheat_rom_t *rom) {
    memset(rom, 0, sizeof(*rom));
    rom->size = file_size;
    if (system == CHEAT_NES) {
        uint32_t program = head_size >= 16 ? head[4] * 16384 : 0;
        rom->start = 16 + ((head[6] & 4) ? 512 : 0);
        if (rom->start + program > file_size) program = 0;
        rom->size = program;
        /* Old dumps have text in the last bytes of the header; the upper mapper digit is junk then. */
        bool junk = (head[7] & 0x0C) != 8 && (head[12] | head[13] | head[14] | head[15]);
        rom->mapper = (head[6] >> 4) | (junk ? 0 : head[7] & 0xF0);
    } else if (system == CHEAT_SNES) {
        rom->hirom = head_size >= 0x10000 && snes_header(head + 0xFFC0);
    }
}

bool cheat_rom_places (cheat_system_t system, const cheat_rom_t *rom, const cheat_code_t *code, uint32_t *first, uint32_t *step, uint32_t *end) {
    uint32_t a = code->address, window, at;
    if (!rom->size) return false;
    *end = rom->start + rom->size;

    if (system == CHEAT_SNES) {
        uint32_t bank = (a >> 16) & 0x7F, offset = a & 0xFFFF;
        at = rom->hirom ? ((bank & 0x3F) << 16) | offset : (bank << 15) | (offset & 0x7FFF);
        uint32_t full = 1;
        while (full < rom->size) full <<= 1;
        at &= full - 1;
        *first = at;
        *step = full;
        return at < rom->size;
    }

    if (system == CHEAT_GB) {
        /* Up to 0x3FFF is always there; above that any bank can be, so all of them are looked at. */
        *first = a;
        *step = 0x4000;
        if (a < 0x4000) *end = 0x4000;
        return a < rom->size;
    }

    /* NES: which part of the game sits at an address depends on the cartridge type. */
    bool any = code->compare < 0;
    a -= 0x8000;
    if (rom->size <= 0x8000) {
        *first = rom->start + (a & (rom->size - 1));
        *step = 0x8000;
        return true;
    }
    switch (rom->mapper) {
        case 7: case 11: case 34: case 66:
            window = 0x8000;
            break;
        case 1: case 2: case 10: case 30: case 71:
            window = 0x4000;
            /* The upper half is always the last bank. */
            if (a >= 0x4000 && (any || rom->mapper != 1)) {
                *first = *end - 0x4000 + (a & 0x3FFF);
                *step = 0x4000;
                return true;
            }
            break;
        default:
            window = 0x2000;
            if (a >= 0x6000) {
                *first = *end - 0x2000 + (a & 0x1FFF);
                *step = 0x2000;
                return true;
            }
            break;
    }
    *first = rom->start + (a & (window - 1));
    *step = window;
    return true;
}

bool cheat_ram_address (cheat_system_t system, const cheat_code_t *code, uint32_t *address) {
    uint32_t a = code->address & 0xFFFF;
    *address = code->address;
    switch (system) {
        case CHEAT_NES:
            return a < 0x2000 || (a >= 0x6000 && a < 0x8000);
        case CHEAT_SNES:
            if ((code->address >> 17) == 0x3F) {
                *address = code->address & 0x1FFFF;
                return true;
            }
            *address = a;
            return a < 0x2000 && ((code->address >> 16) & 0x7F) < 0x40;
        case CHEAT_GB:
            return (a >= 0xA000 && a < 0xE000) || (a >= 0xFF80 && a < 0xFFFF);
        default:
            return false;
    }
}
