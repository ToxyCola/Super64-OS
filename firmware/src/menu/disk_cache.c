/**
 * @file disk_cache.c
 * @brief Keeps recently read parts of the SD card in the cart's own memory
 * @ingroup menu
 *
 * These carts are slow at sending the card's data to the console, but quick at copying it to
 * their own memory, which the console then reads at full speed. Finding a file means going
 * through its folder from the start, 512 bytes at a time, so with thousands of games in a
 * folder every single file took seconds to open.
 *
 * This sits between the file system and the card. Reads go through blocks held on the cart.
 * Writes go straight to the card and drop the block they touch.
 */

#include <string.h>

#include <fatfs/ff.h>
#include <fatfs/diskio.h>
#include <libcart/cart.h>
#include <rdk.h>

#include "disk_cache.h"
#include "utils/utils.h"

#define SECTOR          (512)
#define BLOCK_SECTORS   (32)
#define BLOCK_SIZE      (BLOCK_SECTORS * SECTOR)
#define BLOCKS          (256)
#define CACHE_ADDRESS   (0x12800000)        /* 40 MB into the cart: past the menu and its other scratch areas */
#define CACHE_SIZE      (BLOCKS * BLOCK_SIZE)
#define EMPTY           (0xFFFFFFFF)

DRESULT __real_disk_read (BYTE pdrv, BYTE *buffer, LBA_t sector, UINT count);
DRESULT __real_disk_write (BYTE pdrv, const BYTE *buffer, LBA_t sector, UINT count);

static bool active, checked, works;
static uint32_t blocks[BLOCKS];     /* which part of the card each one holds */
static uint32_t used[BLOCKS], now;
static int recent;

static void forget_all (void) {
    memset(blocks, 0xFF, sizeof(blocks));
}

static void fetch (int slot, uint32_t offset, BYTE *buffer, uint32_t size) {
    static uint8_t bounce[SECTOR] __attribute__((aligned(16)));
    uint32_t from = CACHE_ADDRESS + slot * BLOCK_SIZE + offset;
    while (size) {
        uint32_t part = size < SECTOR ? size : SECTOR;
        data_cache_hit_writeback_invalidate(bounce, sizeof(bounce));
        dma_read_raw_async(bounce, from, SECTOR);
        dma_wait();
        memcpy(buffer, bounce, part);
        buffer += part;
        from += part;
        size -= part;
    }
}

/** Where a block is, reading it from the card if needed. -1 if that fails. */
static int find (BYTE pdrv, uint32_t block) {
    if (blocks[recent] == block) return recent;
    int oldest = 0;
    now++;
    for (int i = 0; i < BLOCKS; i++) {
        if (blocks[i] == block) {
            used[i] = now;
            return recent = i;
        }
        if (blocks[i] == EMPTY) used[i] = 0;
        if (used[i] < used[oldest]) oldest = i;
    }
    blocks[oldest] = EMPTY;
    if (__real_disk_read(pdrv, (BYTE *) (0xA0000000 | (CACHE_ADDRESS + oldest * BLOCK_SIZE)), (LBA_t) block * BLOCK_SECTORS, BLOCK_SECTORS) != RES_OK) return -1;
    blocks[oldest] = block;
    used[oldest] = now;
    return recent = oldest;
}

DRESULT __wrap_disk_read (BYTE pdrv, BYTE *buffer, LBA_t sector, UINT count) {
    uint32_t physical = PhysicalAddr(buffer);
    if (!active || pdrv != 0) return __real_disk_read(pdrv, buffer, sector, count);

    if (physical >= 0x00800000) {
        /* Straight to the cart. Nothing kept there survives being written over. */
        if (physical < CACHE_ADDRESS + CACHE_SIZE && physical + count * SECTOR > CACHE_ADDRESS) forget_all();
        return __real_disk_read(pdrv, buffer, sector, count);
    }

    if (!checked) {
        /* Trust this only if it gives the same data as reading the slow way. */
        static uint8_t direct[SECTOR] __attribute__((aligned(16))), cached[SECTOR] __attribute__((aligned(16)));
        checked = true;
        int slot = find(pdrv, sector / BLOCK_SECTORS);
        if (slot >= 0) fetch(slot, (sector % BLOCK_SECTORS) * SECTOR, cached, SECTOR);
        works = slot >= 0 && __real_disk_read(pdrv, direct, sector, 1) == RES_OK && memcmp(direct, cached, SECTOR) == 0;
        if (!works) active = false;
    }

    while (active && count) {
        uint32_t inside = sector % BLOCK_SECTORS;
        UINT part = BLOCK_SECTORS - inside < count ? BLOCK_SECTORS - inside : count;
        int slot = find(pdrv, sector / BLOCK_SECTORS);
        if (slot < 0) break;
        fetch(slot, inside * SECTOR, buffer, part * SECTOR);
        buffer += part * SECTOR;
        sector += part;
        count -= part;
    }
    return count ? __real_disk_read(pdrv, buffer, sector, count) : RES_OK;
}

DRESULT __wrap_disk_write (BYTE pdrv, const BYTE *buffer, LBA_t sector, UINT count) {
    if (active && pdrv == 0) {
        uint32_t first = sector / BLOCK_SECTORS, last = (sector + count - 1) / BLOCK_SECTORS;
        for (int i = 0; i < BLOCKS; i++) if (blocks[i] >= first && blocks[i] <= last) blocks[i] = EMPTY;
    }
    return __real_disk_write(pdrv, buffer, sector, count);
}

void disk_cache_set (bool on) {
    on = on && cart_type == CART_ED && (!checked || works);
    if (on && !active) forget_all();
    active = on;
}
