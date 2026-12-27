#include "Driver_Cfg.h"
#include "Cdd_I2c.h"
#include "Delay.h"
#include "Mcu.h"
#include "Mcu_Reg.h"
#include "Port_Drv.h"

#define I2C_GATE (1U << 21U)
#define I2C_CR1 MCU_REG32(0x40005400U)
#define I2C_CR2 MCU_REG32(0x40005404U)
#define I2C_TIMINGR MCU_REG32(0x40005410U)
#define I2C_ISR MCU_REG32(0x40005418U)
#define I2C_ICR MCU_REG32(0x4000541CU)
#define I2C_RXDR MCU_REG32(0x40005424U)
#define I2C_TXDR MCU_REG32(0x40005428U)
#define RD_WRN (1U << 10U)
#define START (1U << 13U)
#define STOP (1U << 14U)
#define AUTOEND (1U << 25U)
#define TXIS 2U
#define RXNE 4U
#define NACKF 16U
#define STOPF 32U
#define TC 64U
#define BERR 256U
#define ARLO 512U
#define BUSY (1UL << 15U)
#define CLEAR_FLAGS (STOPF | NACKF | BERR | ARLO)
static bool ready;
static uint32 savedMux;

Cdd_I2c_Result Cdd_I2c_Init(void)
{
    static const Port_AlternatePinConfigType pins[] = {
        {BOARD_PIN_SCL, 4U, PORT_PULL_UP, PORT_SPEED_LOW, PORT_OUTPUT_OPEN_DRAIN},
        {BOARD_PIN_SDA, 4U, PORT_PULL_UP, PORT_SPEED_LOW, PORT_OUTPUT_OPEN_DRAIN}
    };
    uint32 start;
    if (ready || (MCU_RCC_APB1ENR1 & I2C_GATE) != 0U) {
        return CDD_I2C_BUSY;
    }
    if ((MCU_RCC_CR & (MCU_HSIRDY | MCU_HSIDIV_MASK)) != MCU_HSIRDY ||
        !Delay_GetCycleCount(&start) || !Port_DrvConfigureOwned(pins, 2U, PORT_I2C)) {
        return CDD_I2C_UNINIT;
    }
    savedMux = MCU_RCC_CCIPR2 & (3U << 12U);
    Mcu_RegUpdate(&MCU_RCC_CCIPR2, 3U << 12U, 2U << 12U);
    MCU_RCC_APB1ENR1 |= I2C_GATE;
    (void)MCU_RCC_APB1ENR1;
    I2C_CR1 = 0U;
    /* HSI 64 MHz / 16. SCL low 5.5 us, high 5 us plus rise/fall and filter delays. */
    I2C_TIMINGR = (15UL << 28U) | (5U << 20U) | (2U << 16U) | (19U << 8U) | 21U;
    I2C_ICR = CLEAR_FLAGS;
    I2C_CR1 = 1U;
    ready = true;
    return CDD_I2C_OK;
}

static Cdd_I2c_Result WaitFlag(uint32 flag)
{
    uint32 start, now;
    if (!Delay_GetCycleCount(&start)) {
        return CDD_I2C_TIMEOUT;
    }
    do {
        uint32 flags = I2C_ISR;
        if ((flags & ARLO) != 0U) { return CDD_I2C_ARBITRATION_LOST; }
        if ((flags & BERR) != 0U) { return CDD_I2C_BUS_ERROR; }
        if ((flags & NACKF) != 0U) { return CDD_I2C_NACK; }
        if ((flags & flag) != 0U) { return CDD_I2C_OK; }
    } while (Delay_GetCycleCount(&now) && (uint32)(now - start) < SystemCoreClock / 200U);
    return CDD_I2C_TIMEOUT;
}

Cdd_I2c_Result Cdd_I2c_Transfer(uint8 address, const uint8 *tx, uint8 txSize,
                                uint8 *rx, uint8 rxSize)
{
    if (!ready) { return CDD_I2C_UNINIT; }
    if (address < 8U || address > 0x77U || (txSize != 0U && tx == NULL) ||
        (rxSize != 0U && rx == NULL)) {
        return CDD_I2C_INVALID;
    }
    if ((I2C_ISR & BUSY) != 0U) { return CDD_I2C_BUSY; }
    I2C_ICR = CLEAR_FLAGS;
    uint32 command = ((uint32)address << 1U) | START;
    Cdd_I2c_Result result = CDD_I2C_OK;
    if (txSize != 0U || rxSize == 0U) {
        I2C_CR2 = command | ((uint32)txSize << 16U) | (rxSize == 0U ? AUTOEND : 0U);
        for (uint8 i = 0U; i < txSize; ++i) {
            result = WaitFlag(TXIS);
            if (result != CDD_I2C_OK) { break; }
            I2C_TXDR = tx[i];
        }
        if (result == CDD_I2C_OK && rxSize != 0U) {
            result = WaitFlag(TC);
        }
    }
    if (result == CDD_I2C_OK && rxSize != 0U) {
        I2C_CR2 = command | RD_WRN | ((uint32)rxSize << 16U) | AUTOEND;
        for (uint8 i = 0U; i < rxSize; ++i) {
            result = WaitFlag(RXNE);
            if (result != CDD_I2C_OK) { break; }
            rx[i] = (uint8)I2C_RXDR;
        }
    }
    if (result == CDD_I2C_OK) {
        result = WaitFlag(STOPF);
    }
    if (result != CDD_I2C_OK && result != CDD_I2C_ARBITRATION_LOST) {
        if (result != CDD_I2C_NACK && (I2C_ISR & BUSY) != 0U) {
            I2C_CR2 = STOP;
        }
        if (!Mcu_RegWait(&I2C_ISR, BUSY, 0U)) {
            I2C_CR1 = 0U;
            (void)I2C_CR1;
            I2C_CR1 = 1U;
            result = CDD_I2C_TIMEOUT;
        }
    }
    I2C_ICR = CLEAR_FLAGS;
    return result;
}

void Cdd_I2c_DeInit(void)
{
    if (ready) {
        I2C_CR1 = 0U;
        MCU_RCC_APB1ENR1 &= ~I2C_GATE;
        Mcu_RegUpdate(&MCU_RCC_CCIPR2, 3U << 12U, savedMux);
        Port_DrvRelease(PORT_I2C);
        ready = false;
    }
}
