#include "Eth.h"
#include "Det.h"
#include "Delay.h"
#include "Mcu.h"
#include "Port_Drv.h"
#include "Mcu_Reg.h"

#define ETH_REG(offset) MCU_REG32(0x40028000U + (offset))
#define MAC_CR ETH_REG(0U)
#define MTL_TX ETH_REG(0xD00U)
#define MTL_RX ETH_REG(0xD30U)
#define DMA_MODE ETH_REG(0x1000U)
#define DMA_TX ETH_REG(0x1104U)
#define DMA_RX ETH_REG(0x1108U)
#define TX_TAIL ETH_REG(0x1120U)
#define RX_TAIL ETH_REG(0x1128U)
#define DMA_STATUS ETH_REG(0x1160U)
#define DMA_FATAL (1U << 12U)
#define RCC_AHB1ENR MCU_REG32(0x58024538U)
#define RCC_APB4ENR MCU_REG32(0x58024554U)
#define SBS_PMCR MCU_REG32(0x58000500U)
#define SCB_CCR MCU_REG32(0xE000ED14U)
#define DCACHE_ON (1U << 16U)
#define FRAME_SIZE 1536U
#define HEADER 14U
#define FCS 4U
#define RING 4U
#define OWN (1UL << 31U)
#define FIRST (1U << 29U)
#define LAST (1U << 28U)
#define RX_VALID (1U << 24U)
#define DESC_ERROR (1U << 15U)
#define MAC_LOOPBACK ((1U << 14U) | (1U << 13U) | (1U << 12U))
#define ADDRESS(ptr) ((uint32)(uintptr_t)(ptr))

typedef struct { volatile uint32 w[4]; } Descriptor;
_Static_assert(sizeof(Descriptor) == 16U, "ETH DMA descriptor stride");
#define ETH_START_SEC_VAR_CLEARED_DMA
#include "MemMap.h"
static Descriptor tx[RING] MCAL_SECTION;
static Descriptor rx[RING] MCAL_SECTION;
static uint8 txData[RING][FRAME_SIZE] MCAL_SECTION;
static uint8 rxData[RING][FRAME_SIZE] MCAL_SECTION;
#define ETH_STOP_SEC_VAR_CLEARED_DMA
#include "MemMap.h"
static Eth_ConfigType cfg;
static Eth_ModeType mode;
static bool initialized, reserved, pending, confirmation;
static uint8 txIndex, rxIndex;
static uint16 capacity;
static bool dispatching;
static uint32 submitted;

static bool Eth_Check(uint8 controller, uint8 api, bool pointerValid)
{
    uint8 error = !initialized ? 2U : controller != 0U ? 1U : !pointerValid ? 3U : 0U;
    if (error != 0U) {
        (void)Det_ReportError(ETH_MODULE_ID, 0U, api, error);
        return false;
    }
    return true;
}

static bool Eth_Active(uint8 api)
{
    if (mode != ETH_MODE_ACTIVE) {
        (void)Det_ReportError(ETH_MODULE_ID, 0U, api, 5U);
        return false;
    }
    return true;
}

static void Eth_Confirm(uint8 index, Std_ReturnType result)
{
    if (confirmation && cfg.txConfirmation != NULL) {
        dispatching = true;
        cfg.txConfirmation(index, result);
        dispatching = false;
    }
}

static void Eth_ReturnRx(uint8 i)
{
    rx[i].w[0] = ADDRESS(rxData[i]);
    rx[i].w[1] = 0U;
    rx[i].w[2] = 0U;
    __asm volatile ("dmb" ::: "memory");
    rx[i].w[3] = OWN | RX_VALID;
}

static bool Eth_Reset(void)
{
    DMA_MODE = 1U;
    return Mcu_RegWait(&DMA_MODE, 1U, 0U);
}

void Eth_Init(const Eth_ConfigType *config)
{
    const Port_AlternatePinConfigType ref = {
        GPIO_PIN_PB6, 11U, PORT_PULL_NONE, PORT_SPEED_VERY_HIGH, PORT_OUTPUT_PUSH_PULL
    };
    if (config == NULL) {
        (void)Det_ReportError(ETH_MODULE_ID, 0U, 1U, 3U);
        return;
    }
    if (dispatching || (config->address[0] & 1U) != 0U || mode == ETH_MODE_ACTIVE ||
        (SCB_CCR & DCACHE_ON) != 0U || !Port_DrvConfigureOwned(&ref, 1U, PORT_ETH)) {
        (void)Det_ReportError(ETH_MODULE_ID, 0U, 1U, 0x80U);
        return;
    }
    initialized = false;
    RCC_APB4ENR |= 2U;
    (void)RCC_APB4ENR;
    Mcu_RegUpdate(&SBS_PMCR, 7U << 21U, 4U << 21U);
    MCU_RCC_CCIPR1 &= ~(3U << 16U);
    RCC_AHB1ENR |= 7U << 15U;
    (void)RCC_AHB1ENR;
    if (!Eth_Reset()) {
        (void)Det_ReportRuntimeError(ETH_MODULE_ID, 0U, 1U, 0x80U);
        return;
    }
    cfg = *config;
    initialized = true;
}

static void Eth_Start(void)
{
    for (uint8 i = 0U; i < RING; ++i) {
        tx[i].w[3] = 0U;
        Eth_ReturnRx(i);
    }
    rxIndex = txIndex = 0U;
    reserved = pending = false;
    const uint8 *a = cfg.address;
    ETH_REG(0x300U) = ((uint32)a[5] << 8U) | a[4];
    ETH_REG(0x304U) = ((uint32)a[3] << 24U) | ((uint32)a[2] << 16U) | ((uint32)a[1] << 8U) | a[0];
    MTL_TX |= 2U;
    MTL_RX |= 32U;
    ETH_REG(0x1114U) = ADDRESS(tx);
    ETH_REG(0x111CU) = ADDRESS(rx);
    ETH_REG(0x112CU) = RING - 1U;
    ETH_REG(0x1130U) = RING - 1U;
    __asm volatile ("dmb" ::: "memory");
    RX_TAIL = ADDRESS(&rx[RING]);
    TX_TAIL = ADDRESS(tx);
    MAC_CR = MAC_LOOPBACK | 3U;
    DMA_RX = (8U << 16U) | (FRAME_SIZE << 1U) | 1U;
    DMA_TX = (8U << 16U) | 1U;
}

Std_ReturnType Eth_SetControllerMode(uint8 controller, Eth_ModeType next)
{
    if (!Eth_Check(controller, 3U, true) || dispatching) { return E_NOT_OK; }
    if ((uint32)next > ETH_MODE_ACTIVE) {
        (void)Det_ReportError(ETH_MODULE_ID, 0U, 3U, 5U);
        return E_NOT_OK;
    }
    if (mode != next) {
        if (next == ETH_MODE_ACTIVE) {
            if ((SCB_CCR & DCACHE_ON) != 0U) {
                return E_NOT_OK;
            }
            Eth_Start();
        } else {
            reserved = pending = false;
            MAC_CR = MAC_LOOPBACK;
            DMA_TX &= ~1U;
            DMA_RX &= ~1U;
            if (!Eth_Reset()) {
                initialized = false;
                mode = ETH_MODE_DOWN;
                return E_NOT_OK;
            }
        }
        mode = next;
    }
    return E_OK;
}

Std_ReturnType Eth_GetControllerMode(uint8 controller, Eth_ModeType *value)
{
    if (!Eth_Check(controller, 4U, value != NULL)) { return E_NOT_OK; }
    *value = mode;
    return E_OK;
}

void Eth_GetPhysAddr(uint8 controller, uint8 *address)
{
    if (Eth_Check(controller, 8U, address != NULL)) {
        for (uint8 i = 0U; i < 6U; ++i) {
            address[i] = cfg.address[i];
        }
    }
}

BufReq_ReturnType Eth_ProvideTxBuffer(uint8 controller, uint8 priority, Eth_BufIdxType *index,
                                     Eth_DataType **data, uint16 *length)
{
    if (!Eth_Check(controller, 9U, index != NULL && data != NULL && length != NULL) ||
        !Eth_Active(9U) || priority != 0U || *length == 0U || (DMA_STATUS & DMA_FATAL) != 0U) {
        return BUFREQ_E_NOT_OK;
    }
    if (pending || reserved) { return BUFREQ_E_BUSY; }
    if (*length > ETH_MAX_PAYLOAD) {
        *length = ETH_MAX_PAYLOAD;
        return BUFREQ_E_OVFL;
    }
    capacity = *length;
    *data = &txData[txIndex][HEADER];
    *index = txIndex;
    reserved = true;
    return BUFREQ_OK;
}

Std_ReturnType Eth_CancelTxBuffer(uint8 controller, Eth_BufIdxType index)
{
    if (!Eth_Check(controller, 0x80U, true) || !Eth_Active(0x80U)) { return E_NOT_OK; }
    if (!reserved || index != txIndex) { return E_NOT_OK; }
    reserved = false;
    return E_OK;
}

Std_ReturnType Eth_Transmit(uint8 controller, Eth_BufIdxType index, Eth_FrameType type,
                            boolean confirm, uint16 length, const uint8 *destination)
{
    if (!Eth_Check(controller, 0x0AU, destination != NULL) || !Eth_Active(0x0AU)) {
        return E_NOT_OK;
    }
    if (!reserved || index != txIndex) {
        (void)Det_ReportError(ETH_MODULE_ID, 0U, 0x0AU, 4U);
        return E_NOT_OK;
    }
    reserved = false;
    if (length == 0U || length > capacity ||
        (DMA_STATUS & DMA_FATAL) != 0U || !Delay_GetCycleCount(&submitted)) {
        return E_NOT_OK;
    }
    uint8 *frame = txData[index];
    for (uint8 i = 0U; i < 6U; ++i) {
        frame[i] = destination[i];
        frame[i + 6U] = cfg.address[i];
    }
    frame[12] = (uint8)(type >> 8U);
    frame[13] = (uint8)type;
    uint32 bytes = length + HEADER;
    tx[index].w[0] = ADDRESS(frame);
    tx[index].w[1] = 0U;
    tx[index].w[2] = bytes;
    confirmation = confirm != FALSE;
    pending = true;
    __asm volatile ("dmb" ::: "memory");
    tx[index].w[3] = OWN | FIRST | LAST | bytes;
    __asm volatile ("dmb" ::: "memory");
    TX_TAIL = ADDRESS(&tx[(index + 1U) % RING]);
    return E_OK;
}

void Eth_TxConfirmation(uint8 controller)
{
    if (!Eth_Check(controller, 0x0CU, true) || !Eth_Active(0x0CU) || dispatching) { return; }
    uint32 flags = tx[txIndex].w[3];
    uint32 now;
    bool expired = pending && (flags & OWN) != 0U &&
        (!Delay_GetCycleCount(&now) || (uint32)(now - submitted) >= SystemCoreClock / 100U);
    if ((DMA_STATUS & DMA_FATAL) != 0U || expired) {
        bool failed = pending && confirmation;
        uint8 index = txIndex;
        Std_ReturnType rc = Eth_SetControllerMode(0U, ETH_MODE_DOWN);
        (void)Det_ReportRuntimeError(ETH_MODULE_ID, 0U, 0x0CU, rc == E_OK ? 0x82U : 0x83U);
        if (failed) { Eth_Confirm(index, E_NOT_OK); }
        return;
    }
    if (pending && (flags & OWN) == 0U) {
        Std_ReturnType rc = (flags & (OWN | DESC_ERROR)) == 0U ? E_OK : E_NOT_OK;
        uint8 finished = txIndex;
        txIndex = (txIndex + 1U) % RING;
        pending = false;
        Eth_Confirm(finished, rc);
    }
}

void Eth_Receive(uint8 controller, uint8 queue, Eth_RxStatusType *status)
{
    if (!Eth_Check(controller, 0x0BU, status != NULL)) { return; }
    *status = ETH_NOT_RECEIVED;
    if (!Eth_Active(0x0BU) || queue != 0U || dispatching ||
        (DMA_STATUS & DMA_FATAL) != 0U) { return; }
    uint32 flags = rx[rxIndex].w[3];
    if ((flags & OWN) != 0U) { return; }
    __asm volatile ("dmb" ::: "memory");
    dispatching = true;
    uint8 *frame = rxData[rxIndex];
    uint32 length = flags & 0x7FFFU;
    if ((flags & (FIRST | LAST | DESC_ERROR)) == (FIRST | LAST) &&
        length >= HEADER + FCS && length <= HEADER + ETH_MAX_PAYLOAD + FCS) {
        if (cfg.rxIndication != NULL) {
            cfg.rxIndication((uint16)((frame[12] << 8U) | frame[13]), &frame[6],
                             &frame[HEADER], (uint16)(length - HEADER - FCS));
        }
        *status = ETH_RECEIVED;
    } else {
        (void)Det_ReportRuntimeError(ETH_MODULE_ID, 0U, 0x0BU, 0x81U);
    }
    Eth_ReturnRx(rxIndex);
    rxIndex = (rxIndex + 1U) % RING;
    __asm volatile ("dmb" ::: "memory");
    RX_TAIL = ADDRESS(&rx[rxIndex]);
    dispatching = false;
    if (*status == ETH_RECEIVED && (rx[rxIndex].w[3] & OWN) == 0U) {
        *status = ETH_RECEIVED_MORE_DATA_AVAILABLE;
    }
}

void Eth_GetVersionInfo(Std_VersionInfoType *info)
{
    if (info == NULL) {
        (void)Det_ReportError(ETH_MODULE_ID, 0U, 0x0DU, 3U);
        return;
    }
    *info = (Std_VersionInfoType){0U, ETH_MODULE_ID, 1U, 0U, 0U};
}
