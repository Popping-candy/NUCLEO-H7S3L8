#ifndef CDD_RECORD_H
#define CDD_RECORD_H
#include "Std_Types.h"

#define CDD_RECORD_LENGTH 12U
#define CDD_RECORD_CAPACITY 256U

typedef struct { uint8 bytes[CDD_RECORD_LENGTH]; } Cdd_RecordType;
typedef enum {
    CDD_RECORD_OK, CDD_RECORD_EMPTY, CDD_RECORD_FULL, CDD_RECORD_INVALID,
    CDD_RECORD_IO_ERROR, CDD_RECORD_BUSY, CDD_RECORD_CORRUPT, CDD_RECORD_RECOVERED
} Cdd_RecordResult;

/* Exclusive use of the existing Efls sector. Never erases automatically.
 * ReadLatest publishes a result only for OK or RECOVERED. */
Cdd_RecordResult Cdd_Record_ReadLatest(Cdd_RecordType *record);
Cdd_RecordResult Cdd_Record_Append(const Cdd_RecordType *record);
#endif
