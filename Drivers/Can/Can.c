#include "Can.h"
#include "Mcu_Reg.h"
#include "Det.h"
#include "Delay.h"
#include "Mcu.h"
#include "SchM.h"

#define RCC_APB1ENR2 MCU_REG32(0x5802454CU)
#define CAN_GATE (1UL << 8U)
#define CAN_REG(off) MCU_REG32(0x4000A000U + (off))
#define CAN_DBTP CAN_REG(0x0CU)
#define CAN_ECR CAN_REG(0x40U)
#define CAN_PSR CAN_REG(0x44U)
#define FDOE (1UL << 8U)
#define BRSE (1UL << 9U)
#define FDF (1UL << 21U)
#define BRS (1UL << 20U)
#define CAN_TEST CAN_REG(0x10U)
#define CAN_CCCR CAN_REG(0x18U)
#define CAN_NBTP CAN_REG(0x1CU)
#define CAN_IR CAN_REG(0x50U)
#define CAN_RXGFC CAN_REG(0x80U)
#define CAN_RXF0S CAN_REG(0x90U)
#define CAN_RXF0A CAN_REG(0x94U)
#define CAN_TXFQS CAN_REG(0xC4U)
#define CAN_TXBRP CAN_REG(0xC8U)
#define CAN_TXBAR CAN_REG(0xCCU)
#define CAN_TXBCR CAN_REG(0xD0U)
#define CAN_TXBTO CAN_REG(0xD4U)
#define CAN_CKDIV CAN_REG(0x100U)
#define INIT 1U
#define CCE 2U
#define MON (1U << 5U)
#define TEST (1U << 7U)
#define LBCK (1U << 4U)
#define XTD (1U << 30U)
#define RX_LOST (1U << 2U)

/* Fixed H7RS message RAM, word offsets. 28 standard and 8 extended filters,
 * two 3-element RX FIFOs, 3 TX events and 3 TX buffers. */
#define RAM ((volatile uint32 *)0x4000AC00U)
#define ELEMENT 18U
#define RX_START (28U + 8U * 2U)
#define TX_START (RX_START + 6U * ELEMENT + 3U * 2U)
static const uint8 dlcBytes[16] = {0U,1U,2U,3U,4U,5U,6U,7U,8U,12U,16U,20U,24U,32U,48U,64U};
static Can_ConfigType callbacks;
static Can_ControllerStateType mode;
static Can_ControllerStateType requested;
static uint32 pending, submitted;
/* The task owns the three MainFunctions. Only Write and queries may re-enter
 * from an indication, never a second dispatch or a controller transition. */
static bool recovering, dispatching;
static PduIdType txHandle;

static Std_ReturnType Can_Error(uint8 api, uint8 error)
{
    (void)Det_ReportError(CAN_MODULE_ID, 0U, api, error);
    return E_NOT_OK;
}

static bool Can_Configure(void)
{
    CAN_CCCR |= INIT;
    if (!Mcu_RegWait(&CAN_CCCR, INIT, INIT)) {
        return false;
    }
    CAN_CCCR |= CCE;
    uint32 format = callbacks.frameMode == CAN_CLASSIC ? 0U :
                    (callbacks.frameMode == CAN_FD ? FDOE : FDOE | BRSE);
    CAN_CCCR = INIT | CCE | MON | TEST | format;
    /* 24 MHz / 1 / (1 + 8 + 3), SJW=2. No off-board propagation delay. */
    if (format != 0U) { CAN_DBTP = (7U << 8U) | (2U << 4U) | 1U; }
    CAN_TEST = LBCK;
    CAN_CKDIV = 0U;
    /* 24 MHz HSE / 3 / (1 + 12 + 3) = 500 kbit/s. */
    CAN_NBTP = (2U << 25U) | (2U << 16U) | (11U << 8U) | 2U;
    CAN_RXGFC = 3U; /* no remote frames, all data to FIFO0 */
    CAN_IR = 0xFFFFFFU;
    for (uint32 i = 0U; i < TX_START + 3U * ELEMENT; ++i) {
        RAM[i] = 0U;
    }
    return (CAN_CCCR & (TEST | MON | FDOE | BRSE)) == (TEST | MON | format) && (CAN_TEST & LBCK) != 0U;
}

void Can_Init(const Can_ConfigType *config)
{
    if (mode != CAN_CS_UNINIT || config == NULL) {
        (void)Can_Error(0U, config == NULL ? 1U : 5U);
        return;
    }
    if ((uint32)config->frameMode > CAN_FD_BRS) {
        (void)Can_Error(0U, 0x80U);
        return;
    }
    callbacks = *config;
    if ((MCU_RCC_CR & MCU_HSERDY) == 0U || (RCC_APB1ENR2 & CAN_GATE) != 0U) {
        (void)Det_ReportRuntimeError(CAN_MODULE_ID, 0U, 0U, 0x80U);
        return;
    }
    MCU_RCC_CCIPR2 &= ~(3UL << 22U);
    RCC_APB1ENR2 |= CAN_GATE;
    (void)RCC_APB1ENR2;
    if (!Can_Configure()) {
        RCC_APB1ENR2 &= ~CAN_GATE;
        (void)Det_ReportRuntimeError(CAN_MODULE_ID, 0U, 0U, 0x81U);
        return;
    }
    mode = CAN_CS_STOPPED;
    requested = mode;
}

Std_ReturnType Can_SetControllerMode(uint8 controller, Can_ControllerStateType next)
{
    if (controller != 0U || mode == CAN_CS_UNINIT) {
        return Can_Error(3U, controller != 0U ? 4U : 5U);
    }
    if (dispatching || recovering || pending != 0U || mode != requested || mode == next ||
        (next != CAN_CS_STARTED && next != CAN_CS_STOPPED)) {
        return Can_Error(3U, 6U);
    }
    requested = next;
    return E_OK;
}

void Can_MainFunction_Mode(void)
{
    if (dispatching || requested == mode) {
        return;
    }
    bool ok = true;
    if (requested == CAN_CS_STARTED) {
        ok = Can_Configure();
        if (ok) {
            CAN_CCCR &= ~INIT;
        }
    } else {
        CAN_CCCR |= INIT;
    }
    if (!ok || !Mcu_RegWait(&CAN_CCCR, INIT, requested == CAN_CS_STARTED ? 0U : INIT)) {
        requested = mode;
        (void)Det_ReportRuntimeError(CAN_MODULE_ID, 0U, 0x0CU, 0x81U);
        return;
    }
    mode = requested;
    if (callbacks.modeIndication != NULL) {
        dispatching = true;
        callbacks.modeIndication(mode);
        dispatching = false;
    }
}

Std_ReturnType Can_GetControllerMode(uint8 controller, Can_ControllerStateType *state)
{
    if (controller != 0U || state == NULL || mode == CAN_CS_UNINIT) {
        return Can_Error(0x12U, state == NULL ? 1U : controller != 0U ? 4U : 5U);
    }
    *state = mode;
    return E_OK;
}

static Std_ReturnType Can_CheckQuery(uint8 controller, const void *out, uint8 api)
{
    if (mode == CAN_CS_UNINIT || controller != 0U || out == NULL) {
        return Can_Error(api, mode == CAN_CS_UNINIT ? 5U : (controller != 0U ? 4U : 1U));
    }
    return E_OK;
}

Std_ReturnType Can_GetControllerErrorState(uint8 controller, Can_ErrorStateType *state)
{
    if (Can_CheckQuery(controller, state, 0x11U) != E_OK) { return E_NOT_OK; }
    uint32 psr = CAN_PSR;
    *state = (psr & (1U << 7U)) != 0U ? CAN_ERRORSTATE_BUSOFF :
             (psr & (1U << 5U)) != 0U ? CAN_ERRORSTATE_PASSIVE : CAN_ERRORSTATE_ACTIVE;
    return E_OK;
}

Std_ReturnType Can_GetControllerRxErrorCounter(uint8 controller, uint8 *counter)
{
    if (Can_CheckQuery(controller, counter, 0x30U) != E_OK) { return E_NOT_OK; }
    *counter = (uint8)((CAN_ECR >> 8U) & 0x7FU);
    return E_OK;
}

Std_ReturnType Can_GetControllerTxErrorCounter(uint8 controller, uint8 *counter)
{
    if (Can_CheckQuery(controller, counter, 0x31U) != E_OK) { return E_NOT_OK; }
    *counter = (uint8)(CAN_ECR & 0xFFU);
    return E_OK;
}

Std_ReturnType Can_Write(Can_HwHandleType hth, const Can_PduType *pdu)
{
    if (mode != CAN_CS_STARTED || mode != requested || hth != 0U) {
        return Can_Error(6U, hth != 0U ? 2U : 5U);
    }
    if (pdu == NULL || (pdu->length != 0U && pdu->sdu == NULL)) {
        return Can_Error(6U, 1U);
    }
    bool extended = (pdu->id & CAN_EXTENDED_ID) != 0U;
    bool fd = (pdu->id & CAN_FD_ID) != 0U && callbacks.frameMode != CAN_CLASSIC;
    uint32 id = pdu->id & ~(CAN_EXTENDED_ID | CAN_FD_ID);
    if (pdu->length > (fd ? 64U : 8U)) { return Can_Error(6U, 3U); }
    if (id > (extended ? 0x1FFFFFFFU : 0x7FFU)) { return Can_Error(6U, 0x0AU); }
    uint8 dlc = 0U;
    while (dlcBytes[dlc] < pdu->length) { ++dlc; }
    uint32 key = SchM_Enter();
    uint32 fifo = CAN_TXFQS;
    uint32 index = (fifo >> 16U) & 3U;
    if (recovering || pending != 0U || (fifo & (1U << 21U)) != 0U || index >= 3U) {
        SchM_Exit(key);
        return CAN_BUSY;
    }
    if (!Delay_GetCycleCount(&submitted)) {
        SchM_Exit(key);
        (void)Det_ReportRuntimeError(CAN_MODULE_ID, 0U, 6U, 0x84U);
        return E_NOT_OK;
    }
    volatile uint32 *frame = RAM + TX_START + index * ELEMENT;
    frame[0] = extended ? XTD | id : id << 18U;
    frame[1] = ((uint32)dlc << 16U) | (fd ? FDF : 0U) |
               (fd && callbacks.frameMode == CAN_FD_BRS ? BRS : 0U);
    for (uint8 i = 0U; i < dlcBytes[dlc]; i += 4U) {
        uint32 word = 0U;
        for (uint8 j = 0U; j < 4U; ++j) {
            uint32 byte = i + j < pdu->length ? pdu->sdu[i + j] : CAN_FD_PADDING;
            word |= byte << (8U * j);
        }
        frame[2U + i / 4U] = word;
    }
    txHandle = pdu->swPduHandle;
    pending = 1U << index;
    __asm volatile ("dmb" ::: "memory");
    CAN_TXBAR = pending;
    SchM_Exit(key);
    return E_OK;
}

void Can_MainFunction_Write(void)
{
    uint32 key = SchM_Enter();
    if (dispatching || pending == 0U || recovering) {
        SchM_Exit(key);
        return;
    }
    if ((CAN_TXBRP & pending) != 0U) {
        uint32 now;
        if (Delay_GetCycleCount(&now) && (uint32)(now - submitted) < SystemCoreClock / 100U) {
            SchM_Exit(key);
            return;
        }
        /* The completion is uncertain. Do not retry or report a successful frame. */
        recovering = true;
        CAN_TXBCR = pending;
        CAN_CCCR |= INIT;
        SchM_Exit(key);
        bool stopped = Mcu_RegWait(&CAN_CCCR, INIT, INIT);
        key = SchM_Enter();
        if (!stopped) {
            RCC_APB1ENR2 &= ~CAN_GATE;
        }
        mode = stopped ? CAN_CS_STOPPED : CAN_CS_UNINIT;
        requested = mode;
        pending = 0U;
        recovering = false;
        SchM_Exit(key);
        (void)Det_ReportRuntimeError(CAN_MODULE_ID, 0U, 1U, stopped ? 0x84U : 0x85U);
        if (stopped && callbacks.modeIndication != NULL) {
            dispatching = true;
            callbacks.modeIndication(CAN_CS_STOPPED);
            dispatching = false;
        }
        return;
    }
    bool sent = (CAN_TXBTO & pending) != 0U;
    PduIdType finished = txHandle;
    pending = 0U;
    SchM_Exit(key);
    if (!sent) {
        (void)Det_ReportRuntimeError(CAN_MODULE_ID, 0U, 1U, 0x82U);
    } else if (callbacks.txConfirmation != NULL) {
        dispatching = true;
        callbacks.txConfirmation(finished);
        dispatching = false;
    }
}

void Can_MainFunction_Read(void)
{
    if (dispatching || mode != CAN_CS_STARTED || mode != requested || recovering) {
        return;
    }
    if ((CAN_IR & RX_LOST) != 0U) {
        CAN_IR = RX_LOST;
        (void)Det_ReportRuntimeError(CAN_MODULE_ID, 0U, 8U, 1U);
    }
    for (uint8 count = 0U; count < 3U; ++count) {
        uint32 status = CAN_RXF0S;
        uint32 index = (status >> 8U) & 3U;
        if ((status & 15U) == 0U || index >= 3U) {
            break;
        }
        volatile uint32 *frame = RAM + RX_START + index * ELEMENT;
        uint32 header = frame[0];
        uint32 id = (header & XTD) != 0U ? CAN_EXTENDED_ID | (header & 0x1FFFFFFFU)
                                        : (header >> 18U) & 0x7FFU;
        uint32 control = frame[1];
        uint8 length = dlcBytes[(control >> 16U) & 15U];
        if ((control & FDF) != 0U) {
            id |= CAN_FD_ID;
        } else if (length > 8U) {
            length = 8U;
        }
        uint8 data[64];
        for (uint8 i = 0U; i < length; ++i) {
            data[i] = (uint8)(frame[2U + i / 4U] >> (8U * (i % 4U)));
        }
        CAN_RXF0A = index;
        if (callbacks.rxIndication != NULL) {
            dispatching = true;
            callbacks.rxIndication(id, data, length);
            dispatching = false;
        }
    }
}

void Can_DeInit(void)
{
    if (!dispatching && mode == CAN_CS_STOPPED && requested == mode) {
        RCC_APB1ENR2 &= ~CAN_GATE;
        mode = CAN_CS_UNINIT;
        requested = mode;
    } else {
        (void)Can_Error(0x10U, 6U);
    }
}

void Can_GetVersionInfo(Std_VersionInfoType *info)
{
    if (info == NULL) {
        (void)Det_ReportError(CAN_MODULE_ID, 0U, 7U, 1U);
        return;
    }
    *info = (Std_VersionInfoType){0U, CAN_MODULE_ID, 1U, 0U, 0U};
}
