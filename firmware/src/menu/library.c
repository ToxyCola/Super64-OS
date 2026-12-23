/**
 * @file library.c
 * @brief Finds every game on the SD card and sorts it by system
 * @ingroup menu
 *
 * N64 ROMs have to be opened to be told apart, which is slow over this cart's SD
 * port, so results are kept in /menu/library.txt ("type size path" per line).
 * Folders are walked again every time, so added and removed files are noticed.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <fatfs/ff.h>
#include <rdk.h>

#include "cart_load.h"
#include "library.h"
#include "utils/fs.h"
#include "utils/utils.h"

#define CACHE_FILE          "menu/library.txt"
#define CACHE_VERSION       "S64LIB3"
#define MAX_DEPTH           (8)
#define MAX_PATH            (512)
#define MAX_GAMES           (6000)
#define MAX_GAMES_4MB       (1200)
#define PROGRESS_MS         (120)

typedef struct {
    char *path;
    uint32_t size;
    uint8_t type;
} game_t;

typedef struct {
    game_t *items;
    int count, capacity;
} game_list_t;

static game_list_t games, cache;
static library_save_t *saves;
static int save_count, save_capacity;
static entry_t *lists[LIBRARY_COUNT];
static int list_counts[LIBRARY_COUNT];
static bool scanned, truncated, changed;
static library_progress_t *on_progress;
static uint32_t last_progress;

static bool list_add (game_list_t *list, const char *path, uint32_t size, uint8_t type) {
    if (list->count >= (is_memory_expanded() ? MAX_GAMES : MAX_GAMES_4MB)) return false;
    if (list->count == list->capacity) {
        int capacity = list->capacity ? list->capacity * 2 : 128;
        game_t *grown = realloc(list->items, capacity * sizeof(game_t));
        if (!grown) return false;
        list->items = grown;
        list->capacity = capacity;
    }
    char *copy = strdup(path);
    if (!copy) return false;
    list->items[list->count++] = (game_t) { .path = copy, .size = size, .type = type };
    return true;
}

static void list_free (game_list_t *list) {
    for (int i = 0; i < list->count; i++) free(list->items[i].path);
    free(list->items);
    *list = (game_list_t) { 0 };
}

static int compare_path (const void *a, const void *b) {
    return strcmp(((const game_t *) a)->path, ((const game_t *) b)->path);
}

static int compare_name (const void *a, const void *b) {
    return strcasecmp(((const entry_t *) a)->name, ((const entry_t *) b)->name);
}

library_type_t library_classify_n64 (const uint8_t *raw) {
    uint8_t code[4];
    uint32_t magic = (raw[0] << 24) | (raw[1] << 16) | (raw[2] << 8) | raw[3];
    int swap;

    /* The first word holds bus timings: 80 37 12 40 for almost everything. */
    if ((magic >> 24) == 0x80) swap = 0;                /* .z64, big endian */
    else if (((magic >> 16) & 0xFF) == 0x80) swap = 1;  /* .v64, byte swapped */
    else if ((magic & 0xFF) == 0x80) swap = 3;          /* .n64, little endian */
    else return LIBRARY_UNKNOWN;

    /* This menu, or the one it is based on, is not a game, whatever its file is called. */
    static const char *menus[] = { "Super64 Menu", "N64FlashcartMenu", NULL };
    char title[21] = "";
    for (int i = 0; i < 20; i++) title[i] = raw[(0x20 + i) ^ swap];
    for (int i = 0; menus[i]; i++) {
        if (strncasecmp(title, menus[i], strlen(menus[i])) == 0) return LIBRARY_UNKNOWN;
    }

    for (int i = 0; i < 4; i++) code[i] = raw[(0x3B + i) ^ swap];

    /* Retail games all carry a media letter, a two character ID and a region letter. */
    bool media = (code[0] == 'N') || (code[0] == 'C') || (code[0] == 'D') || (code[0] == 'E') || (code[0] == 'Z');
    bool id = isupper(code[1]) || isdigit(code[1]);
    id = id && (isupper(code[2]) || isdigit(code[2]));
    bool region = isupper(code[3]);

    /* "ED" is the ID that homebrew uses to describe its save type to flashcarts. */
    if (!media || !id || !region || (code[1] == 'E' && code[2] == 'D')) {
        return LIBRARY_HOMEBREW;
    }
    return LIBRARY_N64;
}

static bool read_header (const char *path, uint8_t *header, size_t length) {
    FIL file;
    UINT read = 0;
    if (f_open(&file, path, FA_READ) != FR_OK) return false;
    bool ok = (f_read(&file, header, length, &read) == FR_OK) && (read == length);
    f_close(&file);
    return ok;
}

static library_type_t classify (const char *path, uint32_t size) {
    static const char *n64[] = { "z64", "n64", "v64", "rom", "bin", NULL };
    static const char *nes[] = { "nes", NULL };
    static const char *snes[] = { "sfc", "smc", NULL };
    static const char *gb[] = { "gb", "gbc", NULL };
    uint8_t header[64] __attribute__((aligned(16)));

    if (file_has_extensions((char *) path, snes)) {
        /* Banks are 32 KiB; copier headers add 512 bytes. */
        uint32_t extra = size % 1024;
        return (size >= KiB(32) && (extra == 0 || extra == 512)) ? LIBRARY_SNES : LIBRARY_UNKNOWN;
    }
    if (file_has_extensions((char *) path, nes)) {
        return (read_header(path, header, 16) && memcmp(header, "NES\x1A", 4) == 0) ? LIBRARY_NES : LIBRARY_UNKNOWN;
    }
    if (file_has_extensions((char *) path, gb)) {
        /* The console itself refuses cartridges whose header checksum is wrong. */
        uint8_t first[0x150] __attribute__((aligned(16)));
        if (size < KiB(16) || !read_header(path, first, sizeof(first))) return LIBRARY_UNKNOWN;
        uint8_t sum = 0;
        for (int i = 0x134; i < 0x14D; i++) sum = sum - first[i] - 1;
        return sum == first[0x14D] ? LIBRARY_GB : LIBRARY_UNKNOWN;
    }
    if (file_has_extensions((char *) path, n64) && size >= KiB(8)) {
        return read_header(path, header, sizeof(header)) ? library_classify_n64(header) : LIBRARY_UNKNOWN;
    }
    return LIBRARY_UNKNOWN;
}

static bool interesting (const char *name) {
    static const char *all[] = { "z64", "n64", "v64", "rom", "bin", "nes", "sfc", "smc", "gb", "gbc", NULL };
    return file_has_extensions((char *) name, all);
}

static bool ends_with (const char *name, const char *end) {
    size_t a = strlen(name), b = strlen(end);
    return a > b && strcasecmp(name + a - b, end) == 0;
}

static void note_save (const char *path, uint32_t size) {
    uint8_t flag;
    size_t trim;
    if (ends_with(path, ".sav")) { flag = LIBRARY_SAVE_MAIN; trim = 0; }
    else if (ends_with(path, ".sav.bak")) { flag = LIBRARY_SAVE_PREVIOUS; trim = 4; }
    else if (ends_with(path, ".sav.backup")) { flag = LIBRARY_SAVE_BACKUP; trim = 7; }
    else return;
    if (save_count == save_capacity) {
        int capacity = save_capacity ? save_capacity * 2 : 64;
        library_save_t *grown = realloc(saves, capacity * sizeof(library_save_t));
        if (!grown) return;
        saves = grown;
        save_capacity = capacity;
    }
    char *copy = strdup(path);
    if (!copy) return;
    copy[strlen(copy) - trim] = 0;
    saves[save_count++] = (library_save_t) { .path = copy, .size = size, .flags = flag };
}

static int compare_save (const void *a, const void *b) {
    return strcasecmp(((const library_save_t *) a)->path, ((const library_save_t *) b)->path);
}

static int compare_save_name (const void *a, const void *b) {
    return strcasecmp(file_basename(((const library_save_t *) a)->path), file_basename(((const library_save_t *) b)->path));
}

/* One entry per save, however many of its three files exist. */
static void merge_saves (void) {
    int kept = 0;
    if (save_count) qsort(saves, save_count, sizeof(library_save_t), compare_save);
    for (int i = 0; i < save_count; i++) {
        if (kept && strcasecmp(saves[kept - 1].path, saves[i].path) == 0) {
            saves[kept - 1].flags |= saves[i].flags;
            free(saves[i].path);
        } else {
            saves[kept++] = saves[i];
        }
    }
    save_count = kept;
    if (save_count) qsort(saves, save_count, sizeof(library_save_t), compare_save_name);
}

static bool skip_folder (const char *name, int depth) {
    static const char *root_only[] = { "menu", "ED64", "ED64P", "System Volume Information", NULL };
    for (int i = 0; depth == 0 && root_only[i]; i++) {
        if (strcasecmp(name, root_only[i]) == 0) return true;
    }
    return false;
}

static void walk (char *path, int depth) {
    bool saves_only = strcasecmp(file_basename(path), SAVE_DIRECTORY_NAME) == 0 && depth > 0;
    DIR dir;
    FILINFO *info = malloc(sizeof(FILINFO));
    size_t length = strlen(path);

    if (!info || f_opendir(&dir, length ? path : "/") != FR_OK) {
        free(info);
        return;
    }

    while (!truncated && f_readdir(&dir, info) == FR_OK && info->fname[0]) {
        if (info->fname[0] == '.' || (info->fattrib & (AM_HID | AM_SYS))) continue;
        if (length + 1 + strlen(info->fname) >= MAX_PATH) continue;
        sprintf(path + length, "/%s", info->fname);

        if (info->fattrib & AM_DIR) {
            if (!saves_only && depth < MAX_DEPTH + 1 && !skip_folder(info->fname, depth)) walk(path, depth + 1);
        } else if (saves_only || !interesting(info->fname)) {
            note_save(path, info->fsize);
        } else {
            game_t key = { .path = path };
            game_t *known = cache.count ? bsearch(&key, cache.items, cache.count, sizeof(game_t), compare_path) : NULL;
            uint8_t type;
            if (known && known->size == (uint32_t) info->fsize) {
                type = known->type;
            } else {
                type = classify(path, info->fsize);
                changed = true;
            }
            if (!list_add(&games, path, info->fsize, type)) truncated = true;
        }
        path[length] = 0;

        uint32_t now = get_ticks_ms();
        if (on_progress && now - last_progress >= PROGRESS_MS) {
            last_progress = now;
            on_progress(games.count);
        }
    }

    f_closedir(&dir);
    free(info);
}

static void cache_load (const char *path) {
    char line[MAX_PATH + 32];
    FILE *f = fopen(path, "r");
    if (!f) return;
    if (fgets(line, sizeof(line), f) && strncmp(line, CACHE_VERSION, strlen(CACHE_VERSION)) == 0) {
        while (fgets(line, sizeof(line), f)) {
            unsigned type;
            unsigned long size;
            int start = 0;
            line[strcspn(line, "\r\n")] = 0;
            if (sscanf(line, "%u %lu %n", &type, &size, &start) == 2 && start && line[start] == '/' && type <= LIBRARY_UNKNOWN) {
                list_add(&cache, line + start, size, type);
            }
        }
    }
    fclose(f);
    if (cache.count) qsort(cache.items, cache.count, sizeof(game_t), compare_path);
}

static void cache_save (const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "%s\n", CACHE_VERSION);
    for (int i = 0; i < games.count; i++) {
        fprintf(f, "%u %lu %s\n", games.items[i].type, (unsigned long) games.items[i].size, games.items[i].path);
    }
    fclose(f);
}

static void build_lists (void) {
    for (int i = 0; i < games.count; i++) {
        if (games.items[i].type < LIBRARY_COUNT) list_counts[games.items[i].type]++;
    }
    for (int type = 0; type < LIBRARY_COUNT; type++) {
        lists[type] = calloc(list_counts[type] + 1, sizeof(entry_t));
        list_counts[type] = lists[type] ? list_counts[type] : 0;
        int n = 0;
        for (int i = 0; i < games.count && n < list_counts[type]; i++) {
            if (games.items[i].type != type) continue;
            char *name = strdup(file_basename(games.items[i].path));
            if (!name) break;
            char *dot = strrchr(name, '.');
            if (dot && dot != name) *dot = 0;
            /* The list view trims extensions from ROM entries; these are already trimmed. */
            lists[type][n++] = (entry_t) { .name = name, .type = ENTRY_TYPE_ARCHIVED, .size = games.items[i].size, .index = i };
        }
        list_counts[type] = n;
        if (n > 1) qsort(lists[type], n, sizeof(entry_t), compare_name);
    }
}

void library_scan (const char *storage_prefix, library_progress_t *progress) {
    if (scanned) return;
    scanned = true;
    on_progress = progress;
    if (on_progress) on_progress(0);

    char cache_path[64], path[MAX_PATH] = "";
    snprintf(cache_path, sizeof(cache_path), "%s%s", storage_prefix, CACHE_FILE);

    cache_load(cache_path);
    walk(path, 0);
    if (!truncated && (changed || cache.count != games.count)) {
        cache_save(cache_path);
    }
    list_free(&cache);
    merge_saves();
    build_lists();
}

entry_t *library_list (library_type_t type, int *count) {
    *count = (type < LIBRARY_COUNT) ? list_counts[type] : 0;
    return (type < LIBRARY_COUNT) ? lists[type] : NULL;
}

const char *library_path (const entry_t *entry) {
    return games.items[entry->index].path;
}

library_save_t *library_saves (int *count) {
    *count = save_count;
    return saves;
}

const char *library_game_for_save (const char *save_path) {
    static char wanted[MAX_PATH], *found;
    if (strcmp(save_path, wanted) == 0) return found;
    snprintf(wanted, sizeof(wanted), "%s", save_path);
    found = NULL;

    /* /N64/saves/NAME.sav belongs to /N64/NAME.z64; so does /N64/NAME.sav. */
    char stem[MAX_PATH];
    snprintf(stem, sizeof(stem), "%s", save_path);
    stem[strlen(stem) - 4] = 0;
    char *name = strrchr(stem, '/');
    if (name) {
        size_t folder = strlen("/" SAVE_DIRECTORY_NAME);
        if ((size_t) (name - stem) >= folder && strncasecmp(name - folder, "/" SAVE_DIRECTORY_NAME, folder) == 0) {
            memmove(name - folder, name, strlen(name) + 1);
        }
    }
    size_t length = strlen(stem);
    for (int i = 0; i < games.count; i++) {
        const char *path = games.items[i].path;
        if (strncasecmp(path, stem, length) == 0 && path[length] == '.' && !strchr(path + length + 1, '.')) {
            found = games.items[i].path;
            break;
        }
    }
    return found;
}

bool library_truncated (void) {
    return truncated;
}
