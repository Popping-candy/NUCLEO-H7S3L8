#ifndef CDD_I2C_H
#define CDD_I2C_H
#include "Std_Types.h"

typedef enum {
    CDD_I2C_OK, CDD_I2C_INVALID, CDD_I2C_UNINIT, CDD_I2C_BUSY, CDD_I2C_NACK,
    CDD_I2C_ARBITRATION_LOST, CDD_I2C_BUS_ERROR, CDD_I2C_TIMEOUT
} Cdd_I2c_Result;

Cdd_I2c_Result Cdd_I2c_Init(void);
/* Seven-bit address. Two nonempty buffers select repeated START. Both empty probe the address. */
Cdd_I2c_Result Cdd_I2c_Transfer(uint8 address, const uint8 *tx, uint8 txSize,
                                uint8 *rx, uint8 rxSize);
void Cdd_I2c_DeInit(void);
#endif
