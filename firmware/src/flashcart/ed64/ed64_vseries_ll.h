/**
 * @file ed64_vseries_ll.h
 * @brief ED64 V series (and ED64+ / Super 64 clones) low level save access
 * @ingroup flashcart
 */

#ifndef FLASHCART_ED64_VSERIES_LL_H__
#define FLASHCART_ED64_VSERIES_LL_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** Save configuration register bits. */
#define ED64_SAV_EEP_ON     (1 << 0)
#define ED64_SAV_SRM_ON     (1 << 1)
#define ED64_SAV_EEP_16K    (1 << 2)
#define ED64_SAV_SRM_128K   (1 << 3)

#define ED64_SAV_OFF        (0)
#define ED64_SAV_EEPROM4K   (ED64_SAV_EEP_ON)
#define ED64_SAV_EEPROM16K  (ED64_SAV_EEP_ON | ED64_SAV_EEP_16K)
#define ED64_SAV_SRAM32K    (ED64_SAV_SRM_ON)
#define ED64_SAV_SRAM128K   (ED64_SAV_SRM_ON | ED64_SAV_SRM_128K)
#define ED64_SAV_FLASHRAM   (ED64_SAV_SRM_128K)

uint16_t ed64_vseries_ll_get_version (void);
uint16_t ed64_vseries_ll_get_save_config (void);
void ed64_vseries_ll_set_save_config (uint16_t config);

/** Buffers must be 16-byte aligned with an even length. */
void ed64_vseries_ll_sram_read (void *dst, size_t length);
void ed64_vseries_ll_sram_write (const void *src, size_t length);

/** Return false when the cart does not answer as an EEPROM of the given size. */
bool ed64_vseries_ll_eeprom_read (void *dst, size_t length);
bool ed64_vseries_ll_eeprom_write (const void *src, size_t length);

#endif
