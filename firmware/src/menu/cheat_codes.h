/**
 * @file cheat_codes.h
 * @brief Decodes Game Genie, GameShark, Action Replay and plain codes for every system
 * @ingroup menu
 *
 * Nothing here touches the console, so it can be compiled and tested on a PC.
 */

#ifndef CHEAT_CODES_H__
#define CHEAT_CODES_H__

#include <stdbool.h>
#include <stdint.h>

typedef enum { CHEAT_N64, CHEAT_NES, CHEAT_SNES, CHEAT_GB } cheat_system_t;

typedef struct {
    uint32_t address;   /**< N64: code type and address. SNES: 24-bit. GB: bank << 16 | address. */
    uint16_t value;
    int16_t compare;    /**< Only replace this byte, or -1 for any (Game Genie) */
    bool rom;           /**< Changes the game itself rather than its work memory */
} cheat_code_t;

/** What the ROM patcher needs to know about a loaded game. */
typedef struct {
    uint32_t size;      /**< Without the header: all of it (SNES, GB) or the program part (NES) */
    uint32_t start;     /**< Where that begins in the file (NES) */
    int mapper;         /**< NES */
    bool hirom;         /**< SNES */
} cheat_rom_t;

/** Decodes the codes of one cheat. Returns how many, or 0 if any part of it cannot work here. */
int cheat_codes_parse (cheat_system_t system, const char *text, cheat_code_t *out, int max);

/** True for the "Enable Code (Must Be On)" kind, which other N64 cheats rely on. */
bool cheat_is_enabler (const char *description, const cheat_code_t *codes, int count);

/** Reads the header at the start of a loaded game. `head` holds the first 64 KB (or all of a smaller game). */
void cheat_rom_identify (cheat_system_t system, const uint8_t *head, uint32_t head_size, uint32_t file_size, cheat_rom_t *rom);

/**
 * Places in the file a ROM code changes: `first`, then every `step` bytes until `end`.
 * Returns false if the address is not part of the game.
 */
bool cheat_rom_places (cheat_system_t system, const cheat_rom_t *rom, const cheat_code_t *code, uint32_t *first, uint32_t *step, uint32_t *end);

/** Turns a work memory code into the address the emulator expects. False if it is not work memory. */
bool cheat_ram_address (cheat_system_t system, const cheat_code_t *code, uint32_t *address);

#endif
