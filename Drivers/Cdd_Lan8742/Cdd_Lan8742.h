#ifndef CDD_LAN8742_H
#define CDD_LAN8742_H
#include "Std_Types.h"

typedef struct {
    uint32 id;
    uint8 address;
    bool linkUp;
    bool autoNegotiated;
} Cdd_Lan8742_Status;

Std_ReturnType Cdd_Lan8742_Init(void);
Std_ReturnType Cdd_Lan8742_GetStatus(Cdd_Lan8742_Status *status);
#endif
