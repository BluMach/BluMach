/* SCAN comparison rules shared by the floppy and tape back ends.
 *
 * NEC uPD765 family; wording and status table from the Western Digital
 * WD37C65C data sheet (11-14-90), section 16.8 and Table 34, p. 31-38/31-39:
 *  - every byte of the sector must meet the condition;
 *  - FFh, from memory or from the drive, always meets it;
 *  - the condition relates the drive byte to the processor byte, so SCAN LOW
 *    OR EQUAL needs drive <= processor.
 *
 * BluMach modifications: rtzor, Project BluMach, 2026.
 */
#ifndef EMU_FDC_SCAN_H
#define EMU_FDC_SCAN_H

#include <stdint.h>

/* Values returned by fdc_get_compare_condition(). */
#define FDC_SCAN_EQUAL         0
#define FDC_SCAN_LOW_OR_EQUAL  1
#define FDC_SCAN_HIGH_OR_EQUAL 2

/* Sticky differences seen in the sector so far. */
#define FDC_SCAN_DRIVE_LOWER  0x01
#define FDC_SCAN_DRIVE_HIGHER 0x02

/* Result of a sector, passed to fdc_sector_finishcompare(). */
#define FDC_SCAN_NOT_MET   0 /* ST2: SN = 1, SH = 0 */
#define FDC_SCAN_MET_EQUAL 1 /* ST2: SN = 0, SH = 1 */
#define FDC_SCAN_MET       2 /* ST2: SN = 0, SH = 0 */

static inline uint8_t
fdc_scan_compare(uint8_t flags, uint8_t processor, uint8_t drive)
{
    if ((processor == 0xff) || (drive == 0xff) || (processor == drive))
        return flags;

    return flags | ((drive < processor) ? FDC_SCAN_DRIVE_LOWER : FDC_SCAN_DRIVE_HIGHER);
}

static inline int
fdc_scan_result(int condition, uint8_t flags)
{
    if (!flags)
        return FDC_SCAN_MET_EQUAL;
    if ((condition == FDC_SCAN_LOW_OR_EQUAL) && (flags == FDC_SCAN_DRIVE_LOWER))
        return FDC_SCAN_MET;
    if ((condition == FDC_SCAN_HIGH_OR_EQUAL) && (flags == FDC_SCAN_DRIVE_HIGHER))
        return FDC_SCAN_MET;

    return FDC_SCAN_NOT_MET;
}

static inline uint8_t
fdc_scan_st2(int result)
{
    if (result == FDC_SCAN_MET_EQUAL)
        return 0x08;

    return (result == FDC_SCAN_MET) ? 0x00 : 0x04;
}

#endif /* EMU_FDC_SCAN_H */
