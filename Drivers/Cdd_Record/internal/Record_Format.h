#ifndef RECORD_FORMAT_H
#define RECORD_FORMAT_H
#include "Cdd_Record.h"

typedef struct {
    uint32 magic;
    Cdd_RecordType payload;
    uint32 marker, index, crc, inverse;
} Record_Slot;

void Record_Encode(Record_Slot *slot, uint32 index, const Cdd_RecordType *payload);
bool Record_Valid(const Record_Slot *slot, uint32 index);
#endif
