/*
 * Cheat support added to gb64 (https://github.com/lambertjamesd/gb64, commit a5ce8da).
 *
 * gb64 needs the original N64 SDK to build, so patch.py adds this to the finished program
 * instead. "entry" replaces the first 16 instructions: it takes the top 4 KB of memory,
 * loads "stage" there, and "stage" then does what those 16 instructions did.
 *
 * The menu leaves the cheats on the cart just below the game: "S64C", count, then count
 * pairs of (bank << 16 | Game Boy address, value).
 */
#include <regdef.h>
.set noreorder
.set noat

#define BSS_START   0x8002FCA0
#define BSS_SIZE    0x000D5780
#define BOOT        0x800006AC
#define BOOT_STACK  0x80031F48
#define GAME_INPUT  0x8000EF88      /* handleGameboyInput(gameboy, pad), called before every frame */
#define CALL_1      0x8000099C
#define CALL_2      0x800009F0

/* Offsets into struct GameBoy */
#define BANK_D      0x006C          /* memory.memoryMap[0xD] */
#define FAST_RAM    0x0288
#define WORK_RAM    0x0308
#define CART_RAM    0x8308          /* pointer */

#define TABLE       0x800

.section .entry, "ax"
entry:
    lui     t0, 0xA460
    lui     t3, 0xA000
    lw      t2, 0x318(t3)           /* memory size */
    addiu   t2, t2, -0x1000
    sw      t2, 0x318(t3)
    sw      t2, 0x00(t0)
    lui     t1, 0x1012              /* cart offset 0x120000 */
    sw      t1, 0x04(t0)
    ori     t1, zero, 0x7FF
    sw      t1, 0x0C(t0)
1:  lw      t1, 0x10(t0)
    andi    t1, t1, 3
    bnez    t1, 1b
    addu    t4, t3, t2
    jr      t4
    nop

.section .stage, "ax"
stage:                              /* runs uncached, t4 = its own address */
    move    s0, t4
    lui     t0, 0xA460
    lui     t1, 0x5FFF
    ori     t1, t1, 0xFFFF
    and     t1, s0, t1
    addiu   t1, t1, TABLE
    sw      t1, 0x00(t0)
    li      t1, 0x101FF000
    sw      t1, 0x04(t0)
    li      t1, 0x7FF
    sw      t1, 0x0C(t0)
1:  lw      t1, 0x10(t0)
    andi    t1, t1, 3
    bnez    t1, 1b
    nop

    lw      t0, TABLE(s0)
    li      t1, 0x53363443          /* "S64C" */
    bne     t0, t1, start           /* no table: gb64 runs exactly as it always did */
    lw      t0, TABLE + 4(s0)
    beqz    t0, start
    lui     t1, 0x2000
    subu    s1, s0, t1              /* cached address of this block */
    li      t2, 0x1000 - 16
2:  addu    t3, s1, t2
    cache   0x11, 0(t3)             /* forget stale data */
    cache   0x10, 0(t3)             /* and instructions */
    bnez    t2, 2b
    addiu   t2, t2, -16

    addiu   t0, s1, %lo(hook - stage)
    sll     t0, t0, 4
    srl     t0, t0, 6
    lui     t1, 0x0C00              /* jal hook */
    or      t0, t0, t1
    li      t1, CALL_1
    cache   0x11, 0(t1)
    cache   0x10, 0(t1)
    li      t2, CALL_1 + 0x20000000
    sw      t0, 0(t2)
    li      t1, CALL_2
    cache   0x11, 0(t1)
    cache   0x10, 0(t1)
    li      t2, CALL_2 + 0x20000000
    sw      t0, 0(t2)

start:                              /* the original 16 instructions */
    li      t0, BSS_START
    li      t1, BSS_SIZE
3:  sw      zero, 0(t0)
    sw      zero, 4(t0)
    addiu   t0, t0, 8
    addiu   t1, t1, -8
    bnez    t1, 3b
    nop
    li      t2, BOOT
    li      sp, BOOT_STACK
    jr      t2
    nop

    .balign 16
hook:                               /* a0 = gameboy, a1 = pad, both kept */
    move    t9, ra
    bal     1f
    nop
1:  addiu   t8, ra, %lo(TABLE - (1b - stage))
    move    ra, t9
    lw      t0, 4(t8)
next:
    lhu     t1, 10(t8)              /* address */
    lbu     t2, 9(t8)               /* bank, 0 = whichever is in use */
    lbu     t3, 15(t8)              /* value */
    addiu   t0, t0, -1
    srl     t4, t1, 12
    andi    t5, t1, 0x0FFF
    li      t6, 0xC
    beq     t4, t6, store
    addiu   t7, a0, WORK_RAM
    li      t6, 0xD
    bne     t4, t6, not_d
    sll     t6, t2, 12
    bnez    t2, store
    addu    t7, t7, t6
    b       store
    lw      t7, BANK_D(a0)
not_d:
    li      t6, 0xF
    beq     t4, t6, high
    srl     t6, t1, 13
    li      t4, 5                   /* 0xA000-0xBFFF */
    bne     t6, t4, skip
    lui     t7, 1
    addu    t7, t7, a0
    lw      t7, %lo(CART_RAM)(t7)
    b       store
    andi    t5, t1, 0x1FFF
high:
    li      t5, 0xFF80
    subu    t5, t1, t5
    sltiu   t6, t5, 0x7F
    beqz    t6, skip
    addiu   t7, a0, FAST_RAM
store:
    addu    t7, t7, t5
    sb      t3, 0(t7)
skip:
    bnez    t0, next
    addiu   t8, t8, 8
    lui     t0, %hi(GAME_INPUT)
    addiu   t0, t0, %lo(GAME_INPUT)
    jr      t0
    nop
