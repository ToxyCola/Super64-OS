/**
 * @file ed64_vseries_ll.c
 * @brief ED64 V series (and ED64+ / Super 64 clones) low level save access
 * @ingroup flashcart
 *
 * Register layout follows libcart; save bus timings follow Altra64, which has
 * been used on ED64+ class carts for years.
 */

#include <string.h>

#include <rdk.h>

#include "ed64_vseries_ll.h"

#define ED64_SAV_CFG_REG    (0x08040024)
#define ED64_VER_REG        (0x0804002C)
#define ED64_SRAM_BASE      (0x08000000)

#define PI_DOM2_LAT         ((volatile uint32_t *) 0xA4600024)
#define PI_DOM2_PWD         ((volatile uint32_t *) 0xA4600028)
#define PI_DOM2_PGS         ((volatile uint32_t *) 0xA460002C)
#define PI_DOM2_RLS         ((volatile uint32_t *) 0xA4600030)

#define JOYBUS_CMD_IDENTIFY     (0x00)
#define JOYBUS_CMD_EEPROM_READ  (0x04)
#define JOYBUS_CMD_EEPROM_WRITE (0x05)
#define EEPROM_PORT         (4)
#define EEPROM_BLOCK        (8)
#define EEPROM_RETRIES      (200)

typedef struct { uint32_t lat, pwd, pgs, rls; } dom2_t;

static dom2_t dom2_set (dom2_t t) {
    dma_wait();
    dom2_t old = { *PI_DOM2_LAT, *PI_DOM2_PWD, *PI_DOM2_PGS, *PI_DOM2_RLS };
    *PI_DOM2_LAT = t.lat;
    *PI_DOM2_PWD = t.pwd;
    *PI_DOM2_PGS = t.pgs;
    *PI_DOM2_RLS = t.rls;
    return old;
}

/* Registers sit in PI domain 2 as well, and want relaxed timings. */
static const dom2_t dom2_regs = { .lat = 0x40, .pwd = 0x12, .pgs = 0x07, .rls = 0x03 };
static const dom2_t dom2_sram = { .lat = 0x05, .pwd = 0x0C, .pgs = 0x0D, .rls = 0x02 };

static uint16_t reg_read (uint32_t address) {
    dom2_t old = dom2_set(dom2_regs);
    uint16_t value = io_read(address) & 0xFFFF;
    dom2_set(old);
    return value;
}

uint16_t ed64_vseries_ll_get_version (void) {
    return reg_read(ED64_VER_REG);
}

uint16_t ed64_vseries_ll_get_save_config (void) {
    return reg_read(ED64_SAV_CFG_REG);
}

void ed64_vseries_ll_set_save_config (uint16_t config) {
    dom2_t old = dom2_set(dom2_regs);
    io_write(ED64_SAV_CFG_REG, config);
    dma_wait();
    wait_ms(10);
    dom2_set(old);
}

void ed64_vseries_ll_sram_read (void *dst, size_t length) {
    dom2_t old = dom2_set(dom2_sram);
    data_cache_hit_writeback_invalidate(dst, length);
    dma_read_raw_async(dst, ED64_SRAM_BASE, length);
    dma_wait();
    dom2_set(old);
}

void ed64_vseries_ll_sram_write (const void *src, size_t length) {
    dom2_t old = dom2_set(dom2_sram);
    data_cache_hit_writeback((void *) src, length);
    dma_write_raw_async(src, ED64_SRAM_BASE, length);
    dma_wait();
    dom2_set(old);
}

/*
 * The SDK's EEPROM API probes the chip once and caches its type and contents
 * for the rest of the session. This cart changes EEPROM size on the fly (4K for
 * the game just backed up, 16K for the one about to start), so talk to it raw.
 */
static bool eeprom_ready (size_t length) {
    for (int i = 0; i < EEPROM_RETRIES; i++) {
        const uint8_t send[1] = { JOYBUS_CMD_IDENTIFY };
        uint8_t recv[3] = { 0 };
        joybus_exec_cmd(EEPROM_PORT, sizeof(send), sizeof(recv), send, recv);
        size_t size = 0;
        if (recv[1] == 0x80) size = 512;
        if (recv[1] == 0xC0) size = 2048;
        if (size >= length && !(recv[2] & JOYBUS_IDENTIFY_STATUS_EEPROM_BUSY)) {
            return true;
        }
        wait_ms(1);
    }
    return false;
}

bool ed64_vseries_ll_eeprom_read (void *dst, size_t length) {
    if (!eeprom_ready(length)) return false;
    for (size_t offset = 0; offset < length; offset += EEPROM_BLOCK) {
        const uint8_t send[2] = { JOYBUS_CMD_EEPROM_READ, offset / EEPROM_BLOCK };
        joybus_exec_cmd(EEPROM_PORT, sizeof(send), EEPROM_BLOCK, send, (uint8_t *) dst + offset);
    }
    return true;
}

bool ed64_vseries_ll_eeprom_write (const void *src, size_t length) {
    for (size_t offset = 0; offset < length; offset += EEPROM_BLOCK) {
        if (!eeprom_ready(length)) return false;
        uint8_t send[2 + EEPROM_BLOCK] = { JOYBUS_CMD_EEPROM_WRITE, offset / EEPROM_BLOCK };
        uint8_t status;
        memcpy(&send[2], (const uint8_t *) src + offset, EEPROM_BLOCK);
        joybus_exec_cmd(EEPROM_PORT, sizeof(send), sizeof(status), send, &status);
    }
    return eeprom_ready(length);
}
