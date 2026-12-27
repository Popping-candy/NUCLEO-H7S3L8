#include "internal/Record_Format.h"
#include "Crc.h"
#include "Efls_Drv.h"

#define RECORD_MAGIC 0x31474F4CU
#define RECORD_COMMIT 0x21444E45U
_Static_assert(offsetof(Record_Slot, marker) == EFLS_WRITE_SIZE, "First flash word");
_Static_assert(sizeof(Record_Slot) == 2U * EFLS_WRITE_SIZE, "Two flash words");
_Static_assert(CDD_RECORD_CAPACITY * sizeof(Record_Slot) == EFLS_REGION_SIZE, "Sector geometry");

void Record_Encode(Record_Slot *slot, uint32 index, const Cdd_RecordType *payload)
{
    slot->magic = RECORD_MAGIC;
    slot->payload = *payload;
    slot->marker = RECORD_COMMIT;
    slot->index = index;
    slot->crc = Crc_CalculateCRC32P4((const uint8 *)slot, offsetof(Record_Slot, crc), 0U, TRUE);
    slot->inverse = ~slot->crc;
}

bool Record_Valid(const Record_Slot *slot, uint32 index)
{
    return slot->magic == RECORD_MAGIC && slot->marker == RECORD_COMMIT &&
           slot->index == index && slot->crc == ~slot->inverse &&
           slot->crc == Crc_CalculateCRC32P4((const uint8 *)slot, offsetof(Record_Slot, crc), 0U, TRUE);
}

static bool Record_Blank(const Record_Slot *slot)
{
    const uint8 *bytes = (const uint8 *)slot;
    for (uint32 i = 0U; i < sizeof *slot; ++i) {
        if (bytes[i] != 0xFFU) { return false; }
    }
    return true;
}

/* Scan in physical order. Never reuse any slot at or below the high-water mark. */
static Cdd_RecordResult Record_Scan(Cdd_RecordType *latest, uint32 *next)
{
    *next = 0U;
    uint32 valid = 0U;
    for (uint32 i = 0U; i < CDD_RECORD_CAPACITY; ++i) {
        Record_Slot slot;
        if (Efls_DrvRead(i * sizeof slot, &slot, sizeof slot) != EFLS_OK) {
            return CDD_RECORD_IO_ERROR;
        }
        if (Record_Blank(&slot)) { continue; }
        *next = i + 1U;
        if (Record_Valid(&slot, i)) {
            *latest = slot.payload;
            valid = *next;
        }
    }
    if (*next == 0U) { return CDD_RECORD_EMPTY; }
    if (valid == 0U) { return CDD_RECORD_CORRUPT; }
    return valid == *next ? CDD_RECORD_OK : CDD_RECORD_RECOVERED;
}

Cdd_RecordResult Cdd_Record_ReadLatest(Cdd_RecordType *record)
{
    if (record == NULL) { return CDD_RECORD_INVALID; }
    if (!Efls_DrvAcquire()) { return CDD_RECORD_BUSY; }
    Cdd_RecordType latest;
    uint32 next;
    Cdd_RecordResult rc = Record_Scan(&latest, &next);
    if (rc == CDD_RECORD_OK || rc == CDD_RECORD_RECOVERED) { *record = latest; }
    Efls_DrvRelease();
    return rc;
}

Cdd_RecordResult Cdd_Record_Append(const Cdd_RecordType *record)
{
    if (record == NULL) { return CDD_RECORD_INVALID; }
    if (!Efls_DrvAcquire()) { return CDD_RECORD_BUSY; }
    Cdd_RecordType latest;
    uint32 next;
    Cdd_RecordResult rc = Record_Scan(&latest, &next);
    if (rc == CDD_RECORD_OK || rc == CDD_RECORD_EMPTY || rc == CDD_RECORD_RECOVERED) {
        rc = CDD_RECORD_FULL;
        if (next < CDD_RECORD_CAPACITY) {
            Record_Slot slot;
            Record_Encode(&slot, next, record);
            uint32 offset = next * sizeof slot;
            rc = CDD_RECORD_IO_ERROR;
            if (Efls_DrvWrite(offset, &slot, EFLS_WRITE_SIZE) == EFLS_OK &&
                Efls_DrvWrite(offset + EFLS_WRITE_SIZE, (const uint8 *)&slot + EFLS_WRITE_SIZE, EFLS_WRITE_SIZE) == EFLS_OK &&
                Efls_DrvCompare(offset, &slot, sizeof slot) == EFLS_OK) {
                rc = CDD_RECORD_OK;
            }
        }
    }
    Efls_DrvRelease();
    return rc;
}
