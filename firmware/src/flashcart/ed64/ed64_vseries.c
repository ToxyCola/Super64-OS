#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>

#include <fatfs/ff.h>
#include <libcart/cart.h>
#include <rdk.h>

#include "utils/fs.h"
#include "utils/utils.h"

#include "../flashcart_utils.h"
#include "ed64_pseudo_state.h"
#include "ed64_vseries_ll.h"
#include "ed64_vseries.h"

/* ED64 ROM location base address  */
#define ROM_ADDRESS  (0xB0000000)

#define STATE_PATH      "sd:/menu/s64save.ini"
#define SAVE_MAX        KiB(128)
#define VERSION_V3      (0x0300)

static ed64_vseries_save_report_t report = { .result = ED64_SAVE_NOTHING_TO_DO };

static const struct { uint16_t config; size_t size; } save_types[__FLASHCART_SAVE_TYPE_END] = {
    [FLASHCART_SAVE_TYPE_NONE]           = { ED64_SAV_OFF, 0 },
    [FLASHCART_SAVE_TYPE_EEPROM_4KBIT]   = { ED64_SAV_EEPROM4K, 512 },
    [FLASHCART_SAVE_TYPE_EEPROM_16KBIT]  = { ED64_SAV_EEPROM16K, KiB(2) },
    [FLASHCART_SAVE_TYPE_SRAM_256KBIT]   = { ED64_SAV_SRAM32K, KiB(32) },
    [FLASHCART_SAVE_TYPE_SRAM_BANKED]    = { ED64_SAV_SRAM128K, KiB(96) },
    [FLASHCART_SAVE_TYPE_SRAM_1MBIT]     = { ED64_SAV_SRAM128K, KiB(128) },
    [FLASHCART_SAVE_TYPE_FLASHRAM_1MBIT] = { ED64_SAV_FLASHRAM, KiB(128) },
    [FLASHCART_SAVE_TYPE_FLASHRAM_PKST2] = { ED64_SAV_FLASHRAM, KiB(128) },
};

static flashcart_save_type_t current_type = FLASHCART_SAVE_TYPE_NONE;

/* FlashRAM contents are only reachable linearly while the cart is in SRAM mode. */
static bool save_memory_read (flashcart_save_type_t type, void *buffer) {
    uint16_t config = save_types[type].config;
    size_t size = save_types[type].size;
    if (config & ED64_SAV_EEP_ON) {
        ed64_vseries_ll_set_save_config(config);
        return ed64_vseries_ll_eeprom_read(buffer, size);
    }
    ed64_vseries_ll_set_save_config((size > KiB(32)) ? ED64_SAV_SRAM128K : ED64_SAV_SRAM32K);
    ed64_vseries_ll_sram_read(buffer, size);
    ed64_vseries_ll_set_save_config(config);
    return true;
}

static bool save_memory_write (flashcart_save_type_t type, const void *buffer) {
    uint16_t config = save_types[type].config;
    size_t size = save_types[type].size;
    if (config & ED64_SAV_EEP_ON) {
        ed64_vseries_ll_set_save_config(config);
        return ed64_vseries_ll_eeprom_write(buffer, size);
    }
    ed64_vseries_ll_set_save_config((size > KiB(32)) ? ED64_SAV_SRAM128K : ED64_SAV_SRAM32K);
    ed64_vseries_ll_sram_write(buffer, size);
    ed64_vseries_ll_set_save_config(config);
    return true;
}

static bool read_whole_file (const char *path, void *buffer, size_t size) {
    FIL fil;
    UINT br = 0;
    if (f_open(&fil, strip_fs_prefix((char *) path), FA_READ) != FR_OK) return false;
    bool ok = (f_size(&fil) == size) && (f_read(&fil, buffer, size, &br) == FR_OK) && (br == size);
    f_close(&fil);
    return ok;
}

static bool write_whole_file (const char *path, const void *buffer, size_t size) {
    FIL fil;
    UINT bw = 0;
    if (f_open(&fil, strip_fs_prefix((char *) path), FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    bool ok = (f_write(&fil, buffer, size, &bw) == FR_OK) && (bw == size);
    return (f_close(&fil) == FR_OK) && ok;
}

/**
 * Replace a save without ever leaving the card with only a half-written copy:
 * write alongside, read back, and only then swap. The previous save stays as .bak.
 */
static ed64_save_result_t commit_save (const char *path, const uint8_t *data, uint8_t *scratch, size_t size) {
    if (read_whole_file(path, scratch, size) && (memcmp(scratch, data, size) == 0)) {
        return ED64_SAVE_UNCHANGED;
    }

    char temp[512], backup[512];
    if ((snprintf(temp, sizeof(temp), "%s.new", path) >= sizeof(temp)) ||
        (snprintf(backup, sizeof(backup), "%s.bak", path) >= sizeof(backup))) {
        return ED64_SAVE_FAILED;
    }

    if (!write_whole_file(temp, data, size) ||
        !read_whole_file(temp, scratch, size) || (memcmp(scratch, data, size) != 0)) {
        f_unlink(strip_fs_prefix(temp));
        return ED64_SAVE_FAILED;
    }

    const char *fat_path = strip_fs_prefix((char *) path);
    if (file_exists((char *) path)) {
        f_unlink(strip_fs_prefix(backup));
        if (f_rename(fat_path, strip_fs_prefix(backup)) != FR_OK) return ED64_SAVE_FAILED;
    }
    if (f_rename(strip_fs_prefix(temp), fat_path) != FR_OK) {
        f_rename(strip_fs_prefix(backup), fat_path);
        return ED64_SAVE_FAILED;
    }
    return ED64_SAVE_COPIED;
}

static ed64_pseudo_writeback_t pending;

/**
 * This cart has no battery and no firmware help: the game's save sits in cart
 * memory until RESET brings us back here, and is gone once power is cut. The save
 * register reads zero after a cold start, which is how the two are told apart.
 */
static void find_pending_save (void) {
    ed64_pseudo_state_init(STATE_PATH);
    ed64_pseudo_state_load(&pending);

    if (!pending.is_expecting_save_writeback ||
        pending.save_type <= FLASHCART_SAVE_TYPE_NONE || pending.save_type >= __FLASHCART_SAVE_TYPE_END ||
        !pending.last_save_path || !pending.last_save_path[0]) {
        ed64_vseries_ll_set_save_config(ED64_SAV_OFF);
        return;
    }

    snprintf(report.name, sizeof(report.name), "%s", file_basename(pending.last_save_path));
    char *dot = strrchr(report.name, '.');
    if (dot) *dot = 0;

    bool survived = (ed64_vseries_ll_get_save_config() != ED64_SAV_OFF) ||
                    (ed64_vseries_ll_get_version() >= VERSION_V3);
    report.result = survived ? ED64_SAVE_WAITING : ED64_SAVE_LOST_POWER;

    if (!survived) {
        pending.is_expecting_save_writeback = false;
        ed64_pseudo_state_save(&pending);
    }
}

void ed64_vseries_collect_save (void) {
    if (report.result != ED64_SAVE_WAITING) return;

    uint8_t *data = memalign(16, SAVE_MAX);
    uint8_t *scratch = memalign(16, SAVE_MAX);
    report.result = ED64_SAVE_FAILED;
    if (data && scratch && save_memory_read(pending.save_type, data)) {
        report.result = commit_save(pending.last_save_path, data, scratch, save_types[pending.save_type].size);
    }
    free(scratch);
    free(data);

    /* After a failure keep the request, so another RESET tries again. */
    if (report.result != ED64_SAVE_FAILED) {
        pending.is_expecting_save_writeback = false;
        ed64_pseudo_state_save(&pending);
        ed64_vseries_ll_set_save_config(ED64_SAV_OFF);
    }
}

const ed64_vseries_save_report_t *ed64_vseries_get_save_report (void) {
    return &report;
}

static flashcart_firmware_version_t ed64_vseries_get_firmware_version (void) {
    uint16_t version = ed64_vseries_ll_get_version();
    return (flashcart_firmware_version_t) {
        .major = version >> 8,
        .minor = (version >> 4) & 0x0F,
        .revision = version & 0x0F,
    };
}

static const char *ed64_vseries_get_name (void) {
    return (ed64_vseries_ll_get_version() < 0x0200) ? "Super 64 / ED64+" : "Series V EverDrive-64";
}

static flashcart_err_t ed64_vseries_init (void) {
    /* The SD card answering does not mean it holds a filesystem we can read. */
    DIR root;
    if (f_opendir(&root, "/") != FR_OK) {
        return FLASHCART_ERR_SD_CARD;
    }
    f_closedir(&root);
    find_pending_save();
    return FLASHCART_OK;
}

static flashcart_err_t ed64_vseries_deinit (void) {
    /* Lock the registers so the game cannot poke them through save space. */
    cart_exit();
    return FLASHCART_OK;
}

static bool ed64_vseries_has_feature (flashcart_features_t feature) {
    bool is_model_v3 = ed64_vseries_ll_get_version() >= VERSION_V3;
    switch (feature) {
        case FLASHCART_FEATURE_RTC: return is_model_v3;
        case FLASHCART_FEATURE_USB: return is_model_v3;
        case FLASHCART_FEATURE_AUTO_CIC: return is_model_v3;
        default: return false;
    }
}

static flashcart_err_t ed64_vseries_load_rom (char *rom_path, flashcart_progress_callback_t *progress) {
    FIL fil;
    UINT br;

    if (f_open(&fil, strip_fs_prefix(rom_path), FA_READ) != FR_OK) {
        return FLASHCART_ERR_LOAD;
    }

    fatfs_fix_file_size(&fil);

    size_t rom_size = f_size(&fil);

    if (rom_size > MiB(64)) {
        f_close(&fil);
        return FLASHCART_ERR_LOAD;
    }

    size_t sdram_size = rom_size; // (MiB(64) - KiB(128));

    size_t chunk_size = KiB(128);
    for (unsigned int offset = 0; offset < sdram_size; offset += chunk_size) {
        size_t block_size = MIN(sdram_size - offset, chunk_size);
        if (f_read(&fil, (void *) (ROM_ADDRESS + offset), block_size, &br) != FR_OK) {
            f_close(&fil);
            return FLASHCART_ERR_LOAD;
        }
        if (progress) {
            progress(f_tell(&fil) / (float) (f_size(&fil)));
        }
    }
    if (f_tell(&fil) != sdram_size) {
        f_close(&fil);
        return FLASHCART_ERR_LOAD;
    }

    if (f_close(&fil) != FR_OK) {
        return FLASHCART_ERR_LOAD;
    }

    return FLASHCART_OK;
}

static flashcart_err_t ed64_vseries_read_rom (uint32_t rom_offset, void *data, uint32_t data_size) {
    return flashcart_read_rom_bytes(ROM_ADDRESS, MiB(64), rom_offset, data, data_size)
        ? FLASHCART_OK : FLASHCART_ERR_ARGS;
}

static flashcart_err_t ed64_vseries_overwrite_rom (uint32_t rom_offset, const void *data, uint32_t data_size) {
    return flashcart_overwrite_rom_bytes(ROM_ADDRESS, MiB(64), rom_offset, data, data_size)
        ? FLASHCART_OK : FLASHCART_ERR_ARGS;
}

static flashcart_err_t ed64_vseries_load_file (char *file_path, uint32_t rom_offset, uint32_t file_offset) {
    FIL fil;
    UINT br;

    if (f_open(&fil, strip_fs_prefix(file_path), FA_READ) != FR_OK) {
        return FLASHCART_ERR_LOAD;
    }

    fatfs_fix_file_size(&fil);

    size_t file_size = f_size(&fil) - file_offset;

    if (file_size > (MiB(64) - rom_offset)) {
        f_close(&fil);
        return FLASHCART_ERR_ARGS;
    }

    if (f_lseek(&fil, file_offset) != FR_OK) {
        f_close(&fil);
        return FLASHCART_ERR_LOAD;
    }

    if (f_read(&fil, (void *) (ROM_ADDRESS + rom_offset), file_size, &br) != FR_OK) {
        f_close(&fil);
        return FLASHCART_ERR_LOAD;
    }
    if (br != file_size) {
        f_close(&fil);
        return FLASHCART_ERR_LOAD;
    }

    if (f_close(&fil) != FR_OK) {
        return FLASHCART_ERR_LOAD;
    }

    return FLASHCART_OK;
}

static flashcart_err_t ed64_vseries_load_save (char *save_path) {
    size_t size = save_types[current_type].size;
    uint8_t *data = memalign(16, SAVE_MAX);
    uint8_t *check = memalign(16, SAVE_MAX);
    bool ok = data && check &&
        read_whole_file(save_path, data, size) &&
        save_memory_write(current_type, data) &&
        save_memory_read(current_type, check) &&
        (memcmp(data, check, size) == 0);
    free(check);
    free(data);
    return ok ? FLASHCART_OK : FLASHCART_ERR_LOAD;
}

static flashcart_err_t ed64_vseries_set_save_type (flashcart_save_type_t save_type) {
    if (save_type >= __FLASHCART_SAVE_TYPE_END) {
        return FLASHCART_ERR_ARGS;
    }
    current_type = save_type;
    ed64_vseries_ll_set_save_config(save_types[save_type].config);
    return FLASHCART_OK;
}

/* Runs last, once the save is verified in cart memory: leave a note for the next RESET. */
static flashcart_err_t ed64_vseries_set_save_writeback (char *save_path) {
    ed64_pseudo_writeback_t state = {
        .is_expecting_save_writeback = true,
        .is_fram_save_type = (save_types[current_type].config == ED64_SAV_FLASHRAM),
        .save_type = current_type,
        .last_save_path = save_path,
    };
    ed64_pseudo_state_save(&state);
    return FLASHCART_OK;
}

static flashcart_t flashcart_ed64_vseries = {
    .init = ed64_vseries_init,
    .deinit = ed64_vseries_deinit,
    .has_feature = ed64_vseries_has_feature,
    .get_name = ed64_vseries_get_name,
    .get_firmware_version = ed64_vseries_get_firmware_version,
    .rom_write_capacity = MiB(64),
    .load_rom = ed64_vseries_load_rom,
    .read_rom = ed64_vseries_read_rom,
    .overwrite_rom = ed64_vseries_overwrite_rom,
    .load_file = ed64_vseries_load_file,
    .load_save = ed64_vseries_load_save,
    .load_64dd_ipl = NULL,
    .load_64dd_disk = NULL,
    .load_64dd_disks = NULL,
    .get_button_state = NULL,
    .get_input_voltage = NULL,
    .get_battery_voltage = NULL,
    .get_temperature = NULL,
    .get_diagnostics = NULL,
    .set_save_type = ed64_vseries_set_save_type,
    .set_save_writeback = ed64_vseries_set_save_writeback,
    .set_next_boot_mode = NULL,
};


flashcart_t *ed64_vseries_get_flashcart (void) {
    return &flashcart_ed64_vseries;
}
