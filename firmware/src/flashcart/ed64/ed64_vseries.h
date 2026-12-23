/**
 * @file ed64_vseries.h
 * @brief ED64 V series flashcart support
 * @ingroup flashcart 
 */

#ifndef FLASHCART_ED64_VSERIES_H__
#define FLASHCART_ED64_VSERIES_H__


#include "../flashcart.h"


/** @brief What happened to the last game's save when the menu started. */
typedef enum {
    ED64_SAVE_NOTHING_TO_DO,
    ED64_SAVE_WAITING,      /**< Still in cart memory: call ed64_vseries_collect_save() */
    ED64_SAVE_COPIED,
    ED64_SAVE_UNCHANGED,
    ED64_SAVE_LOST_POWER,   /**< Power was cut before RESET, so there was nothing left to copy */
    ED64_SAVE_FAILED,
} ed64_save_result_t;

typedef struct {
    ed64_save_result_t result;
    char name[128];
} ed64_vseries_save_report_t;

const ed64_vseries_save_report_t *ed64_vseries_get_save_report (void);

/** @brief Copy a waiting save to the SD card. Takes a second or two for the largest saves. */
void ed64_vseries_collect_save (void);

/**
 * @addtogroup ED64_Vseries
 * @{
 */

flashcart_t *ed64_vseries_get_flashcart (void);

/** @} */ /* ED64_Vseries */


#endif
