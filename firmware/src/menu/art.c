/**
 * @file art.c
 * @brief Box and cartridge pictures prepared by Super64 Manager
 * @ingroup menu
 */

#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <fatfs/ff.h>
#include <libcart/cart.h>
#include <rdk.h>

#include "art.h"
#include "flashcart/flashcart_utils.h"
#include "ui_components.h"
#include "ui_components/constants.h"
#include "ui_components/ipl.h"
#include "utils/fs.h"
#include "utils/utils.h"

#define HEADER_SIZE     (16)
#define SLOTS           (2)
#define REST_FRAMES     (5)
/* Free cart memory while the menu runs: past the menu itself, below the save area. */
#define SCRATCH         (0xB2000000)

typedef struct {
    uint8_t *file;
    surface_t image;
} picture_t;

enum { BOX, CART };

static picture_t pictures[SLOTS];
static cart3d_t *cart;
static float cart_since;
static char current[512];
static int wait_frames, next_slot = SLOTS;
static const char *folders[SLOTS] = { "box", "cart" };

static cart3d_kind_t cart_kind (const char *path) {
    static const char *nes[] = { "nes", NULL }, *snes[] = { "sfc", "smc", NULL }, *gb[] = { "gb", "gbc", NULL };
    if (file_has_extensions((char *) path, nes)) return CART3D_NES;
    if (file_has_extensions((char *) path, snes)) return CART3D_SNES;
    if (file_has_extensions((char *) path, gb)) return CART3D_GB;
    return CART3D_N64;
}

static void release (picture_t *p) {
    if (!p->file) return;
    rspq_wait();
    free(p->file);
    p->file = NULL;
}

static void release_all (void) {
    cart3d_free(cart);
    cart = NULL;
    for (int i = 0; i < SLOTS; i++) release(&pictures[i]);
}

static uint32_t hash_name (const char *path) {
    uint32_t hash = 0x811C9DC5;
    for (const char *c = file_basename((char *) path); *c; c++) {
        uint8_t byte = *c;
        if (byte >= 'A' && byte <= 'Z') byte += 'a' - 'A';
        hash = (hash ^ byte) * 0x01000193;
    }
    return hash;
}

static bool read_file (FIL *file, uint8_t *buffer, size_t size) {
    UINT read = 0;
    if (cart_type == CART_ED) {
        /* Card to cart memory is done by the cart itself; byte by byte to RAM is very slow. */
        fatfs_fix_file_size(file);
        if (f_read(file, (void *) SCRATCH, f_size(file), &read) != FR_OK || read < size) return false;
        pi_dma_read_data((void *) SCRATCH, buffer, size);
        return true;
    }
    return f_read(file, buffer, size, &read) == FR_OK && read == size;
}

static void load (int slot) {
    char path[64];
    uint32_t hash = hash_name(current);
    snprintf(path, sizeof(path), "/menu/art/%s/%lX/%08lX.IMG", folders[slot], (unsigned long) (hash >> 28), (unsigned long) hash);

    FIL file;
    if (f_open(&file, path, FA_READ) != FR_OK) return;

    size_t size = f_size(&file);
    size_t padded = (size + 15) & ~15;
    uint8_t *data = (size > HEADER_SIZE && size <= HEADER_SIZE + ART_SIZE * ART_SIZE * 2) ? memalign(16, padded) : NULL;
    bool ok = data && read_file(&file, data, size);
    f_close(&file);

    if (ok) {
        int width = (data[4] << 8) | data[5], height = (data[6] << 8) | data[7];
        ok = memcmp(data, "S64A", 4) == 0 && width > 0 && height > 0 &&
             width <= ART_SIZE && height <= ART_SIZE && (width & 3) == 0 &&
             size == HEADER_SIZE + (size_t) width * height * 2;
        if (ok) {
            data_cache_hit_writeback(data, padded);
            pictures[slot].file = data;
            pictures[slot].image = surface_make_linear(data + HEADER_SIZE, FMT_RGBA16, width, height);
            if (slot == CART) {
                cart = cart3d_create(&pictures[slot].image, cart_kind(current));
                cart_since = ui_ipl_time();
            }
        }
    }
    if (!ok) free(data);
}

void art_select (const char *storage_prefix, const char *path) {
    if (cart_type == CART_NULL) return;
    if (!path) path = "";
    if (strncmp(path, current, sizeof(current) - 1) == 0) return;
    snprintf(current, sizeof(current), "%s", path);
    release_all();
    wait_frames = REST_FRAMES;
    next_slot = current[0] ? 0 : SLOTS;
}

void art_poll (void) {
    if (next_slot >= SLOTS) return;
    if (wait_frames > 0) {
        wait_frames--;
        return;
    }
    load(next_slot++);
}

int art_draw (void) {
    const int spacing = 12, top = VISIBLE_AREA_Y0 + TAB_HEIGHT + 12;
    const float aspect = ui_ipl_aspect();
    const int column = ART_SIZE * aspect;
    const int centre = VISIBLE_AREA_X1 - 16 - column / 2;
    int y = top;
    bool any = false;

    rdpq_mode_push();
    rdpq_set_mode_standard();
    if (aspect < 1.0f) rdpq_mode_filter(FILTER_BILINEAR);
    for (int i = 0; i < SLOTS; i++) {
        if (!pictures[i].file) continue;
        surface_t *s = &pictures[i].image;
        any = true;
        if (i == CART && cart) {
            /* A touch smaller than the photo: corners swing towards the viewer. */
            rdpq_mode_pop();
            int height = cart3d_height(cart);
            cart3d_draw(cart, &(cart3d_view_t) {
                .x = centre, .y = y + height / 2, .scale = 0.93f, .angle = cart3d_spin(ui_ipl_time() - cart_since),
            });
            rdpq_mode_push();
            rdpq_set_mode_standard();
            y += height + spacing;
            continue;
        }
        rdpq_tex_blit(s, centre - s->width * aspect / 2, y, &(rdpq_blitparms_t) { .scale_x = aspect, .scale_y = 1.0f });
        y += s->height + spacing;
    }
    rdpq_mode_pop();
    return any ? column : 0;
}

bool art_available (const char *storage_prefix) {
    static int known = -1;
    if (known < 0) {
        FILINFO info;
        known = cart_type != CART_NULL && f_stat("/menu/art", &info) == FR_OK && (info.fattrib & AM_DIR);
    }
    return known;
}

const cart3d_t *art_cart (void) {
    return cart;
}

void art_free (void) {
    release_all();
    current[0] = 0;
    next_slot = SLOTS;
}
