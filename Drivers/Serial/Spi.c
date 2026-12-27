#include "Spi.h"
#include "Port_Drv.h"
#include "Driver_Cfg.h"
#include "Mcu_Reg.h"
#include "Det.h"
#include "Mcu.h"
#include "Delay.h"
#include "Mcal_Irq.h"
#include "SchM.h"
#include "SchM_Spi.h"

#define RCC_APB2ENR MCU_REG32(0x58024550U)
#define RCC_APB2RSTR MCU_REG32(0x58024498U)
#define RCC_CCIPR3 MCU_REG32(0x58024454U)
#define SPI_GATE (1U << 12U)
#define SPI_CR1 MCU_REG32(0x42003000U)
#define SPI_CR2 MCU_REG32(0x42003004U)
#define SPI_CFG1 MCU_REG32(0x42003008U)
#define SPI_CFG2 MCU_REG32(0x4200300CU)
#define SPI_SR MCU_REG32(0x42003014U)
#define SPI_IFCR MCU_REG32(0x42003018U)
#define SPI_TXDR (*(volatile uint8 *)0x42003020U)
#define SPI_RXDR (*(volatile uint8 *)0x42003030U)
#define SPI_SSI (1U << 12U)
#define SPI_START (1U << 9U)
#define SPI_ENABLE 1U
#define SPI_ERRORS 0x3E0U
#define SPI_RXP 1U
#define SPI_TXP 2U
#define SPI_EOT 8U

#define SPI_IER MCU_REG32(0x42003010U)
#define SPI_IRQ 58U
#define SPI_NONE UINT8_MAX
#define SPI_SYNC 0x0AU
#define SPI_ASYNC 0x03U
#define SPI_HW_ERROR 0x80U
#define SPI_UNINIT_ERROR 0x1AU
#define SPI_CHANNEL_ERROR 0x0AU
#define SPI_SEQUENCE_ERROR 0x0CU
#define SPI_POINTER_ERROR 0x10U
#define SPI_SYNC_SPINS 100000U
#define SPI_POLL_STEPS 8U
#define SPI_DEPTH 4U

/* Each job owns one channel. Masks encode membership, increasing bit index
 * gives execution order. Job 0 takes priority over job 1 at dispatch. */
static const uint8 masks[SPI_SEQUENCE_COUNT] = {1U, 2U, 3U};
typedef struct {
    const uint8 *tx;
    uint8 *rx;
    uint16 size;
} Spi_Buffer;
static Spi_Buffer buffers[SPI_JOB_COUNT];
static uint8 ibTx[SPI_IB_SIZE], ibRx[SPI_IB_SIZE];
static bool ibValid;
static Spi_ConfigType device;
static volatile Spi_StatusType status;
static volatile Spi_SeqResultType results[SPI_SEQUENCE_COUNT];
static volatile Spi_JobResultType jobs[SPI_JOB_COUNT];
static Spi_JobResultType previous[SPI_JOB_COUNT];
static bool canceled[SPI_SEQUENCE_COUNT];
static Spi_AsyncModeType mode;
static bool synchronous, notifying;
static uint8 reserved, active, current;
static uint16 sent, received;
static uint32 lastProgress, spins, savedMux;
static volatile uint32 spiFailure[3];

static Std_ReturnType Spi_Error(uint8 api, uint8 code)
{
    (void)Det_ReportError(SPI_MODULE_ID, 0U, api, code);
    return E_NOT_OK;
}

static void Spi_Reset(void)
{
    RCC_APB2RSTR |= SPI_GATE;
    (void)RCC_APB2RSTR;
    RCC_APB2RSTR &= ~SPI_GATE;
}

static void Spi_Configure(void)
{
    Spi_Reset();
    SPI_CR1 = SPI_SSI;
    SPI_CFG1 = ((uint32)device.dividerCode << 28U) | 7U;
    SPI_CFG2 = (1UL << 31U) | (1U << 26U) | (1U << 22U) | ((uint32)device.mode << 24U);
}

void Spi_Init(const Spi_ConfigType *config)
{
    static const Port_PinType pins[] = {BOARD_PIN_SCK, BOARD_PIN_MISO, BOARD_PIN_MOSI, BOARD_PIN_CS};
    if (config == NULL || config->mode > 3U || config->dividerCode > 7U ||
        status != SPI_UNINIT || (RCC_APB2ENR & SPI_GATE) != 0U ||
        (MCU_RCC_CCIPR1 & (3U << 28U)) != 0U || (MCU_RCC_CR & (MCU_HSIDIV_MASK | MCU_HSIRDY)) != MCU_HSIRDY ||
        !Port_DrvReserve(pins, 4U, PORT_SPI)) {
        (void)Spi_Error(0U, status != SPI_UNINIT ? 0x4AU : config == NULL ? SPI_POINTER_ERROR : SPI_HW_ERROR);
        return;
    }
    uint32 key = SchM_Enter();
    device = *config;
    savedMux = RCC_CCIPR3 & (7U << 8U);
    Mcu_RegUpdate(&RCC_CCIPR3, 7U << 8U, 4U << 8U);
    RCC_APB2ENR |= SPI_GATE;
    (void)RCC_APB2ENR;
    Mcal_SetIrq(SPI_IRQ, false);
    Spi_Configure();
    for (uint8 i = 0U; i < SPI_SEQUENCE_COUNT; ++i) { results[i] = SPI_SEQ_OK; }
    for (uint8 i = 0U; i < SPI_JOB_COUNT; ++i) {
        jobs[i] = SPI_JOB_OK;
        buffers[i] = (Spi_Buffer){0};
    }
    ibValid = false;
    active = SPI_NONE;
    current = SPI_NONE;
    reserved = 0U;
    mode = SPI_POLLING_MODE;
    status = SPI_IDLE;
    SchM_Exit(key);
}

Std_ReturnType Spi_DeInit(void)
{
    if (status == SPI_UNINIT) { return Spi_Error(1U, SPI_UNINIT_ERROR); }
    uint32 key = SchM_Enter();
    if (status != SPI_IDLE || notifying) {
        SchM_Exit(key);
        return E_NOT_OK;
    }
    Mcal_SetIrq(SPI_IRQ, false);
    Spi_Reset();
    RCC_APB2ENR &= ~SPI_GATE;
    Mcu_RegUpdate(&RCC_CCIPR3, 7U << 8U, savedMux);
    Port_DrvRelease(PORT_SPI);
    status = SPI_UNINIT;
    SchM_Exit(key);
    return E_OK;
}

static bool Spi_Check(bool valid, uint8 api, uint8 error)
{
    if (status == SPI_UNINIT || !valid) {
        (void)Spi_Error(api, status == SPI_UNINIT ? SPI_UNINIT_ERROR : error);
        return false;
    }
    return true;
}

static bool Spi_BufferFree(uint8 ch)
{
    return jobs[ch] != SPI_JOB_PENDING && jobs[ch] != SPI_JOB_QUEUED;
}

Std_ReturnType Spi_SetupEB(Spi_ChannelType ch, const uint8 *source, uint8 *target, uint16 length)
{
    if (!Spi_Check(ch == 0U, 5U, SPI_CHANNEL_ERROR)) { return E_NOT_OK; }
    if (length == 0U) { return Spi_Error(5U, 0x0DU); }
    uint32 key = SchM_Enter();
    bool free = Spi_BufferFree(ch);
    if (free) { buffers[ch] = (Spi_Buffer){source, target, length}; }
    SchM_Exit(key);
    return free ? E_OK : E_NOT_OK;
}

Std_ReturnType Spi_WriteIB(Spi_ChannelType ch, const uint8 *source)
{
    if (!Spi_Check(ch == 1U, 2U, SPI_CHANNEL_ERROR)) { return E_NOT_OK; }
    uint32 key = SchM_Enter();
    bool free = Spi_BufferFree(ch);
    if (free) {
        for (uint8 i = 0U; i < SPI_IB_SIZE; ++i) {
            ibTx[i] = source == NULL ? device.fillByte : source[i];
        }
        buffers[ch] = (Spi_Buffer){ibTx, ibRx, SPI_IB_SIZE};
    }
    SchM_Exit(key);
    return free ? E_OK : E_NOT_OK;
}

Std_ReturnType Spi_ReadIB(Spi_ChannelType ch, uint8 *target)
{
    if (!Spi_Check(ch == 1U, 4U, SPI_CHANNEL_ERROR)) { return E_NOT_OK; }
    if (target == NULL) { return Spi_Error(4U, SPI_POINTER_ERROR); }
    uint32 key = SchM_Enter();
    bool valid = Spi_BufferFree(ch) && ibValid;
    if (valid) {
        for (uint8 i = 0U; i < SPI_IB_SIZE; ++i) { target[i] = ibRx[i]; }
    }
    SchM_Exit(key);
    return valid ? E_OK : E_NOT_OK;
}

Spi_StatusType Spi_GetStatus(void) { return status; }

Spi_StatusType Spi_GetHWUnitStatus(Spi_HWUnitType unit)
{
    if (!Spi_Check(unit == 0U, 0x0BU, 0x0EU)) { return SPI_UNINIT; }
    return current == SPI_NONE ? SPI_IDLE : SPI_BUSY;
}

Spi_SeqResultType Spi_GetSequenceResult(Spi_SequenceType seq)
{
    return Spi_Check(seq < SPI_SEQUENCE_COUNT, 8U, SPI_SEQUENCE_ERROR) ? results[seq] : SPI_SEQ_FAILED;
}

Spi_JobResultType Spi_GetJobResult(Spi_JobType job)
{
    return Spi_Check(job < SPI_JOB_COUNT, 7U, 0x0BU) ? jobs[job] : SPI_JOB_FAILED;
}

Std_ReturnType Spi_SetAsyncMode(Spi_AsyncModeType requested)
{
    if (status == SPI_UNINIT) { return Spi_Error(0x0DU, SPI_UNINIT_ERROR); }
    uint32 key = SchM_Enter();
    if ((status == SPI_BUSY && !synchronous) || notifying ||
        (requested != SPI_POLLING_MODE && requested != SPI_INTERRUPT_MODE)) {
        SchM_Exit(key);
        return E_NOT_OK;
    }
    mode = requested;
    Mcal_SetIrq(SPI_IRQ, mode == SPI_INTERRUPT_MODE);
    SchM_Exit(key);
    return E_OK;
}

static void Spi_Kick(void)
{
    if (!synchronous && status == SPI_BUSY && mode == SPI_INTERRUPT_MODE) {
        MCU_REG32(0xE000E204U) = 1UL << (SPI_IRQ - 32U);
    }
}

static Std_ReturnType Spi_Submit(uint8 seq, uint8 api)
{
    if (!Spi_Check(seq < SPI_SEQUENCE_COUNT, api, SPI_SEQUENCE_ERROR)) { return E_NOT_OK; }
    uint32 key = SchM_Enter();
    const uint8 mask = masks[seq];
    if (notifying || synchronous || (api == SPI_SYNC && status == SPI_BUSY) || (reserved & mask) != 0U) {
        SchM_Exit(key);
        (void)Det_ReportRuntimeError(SPI_MODULE_ID, 0U, api, api == SPI_SYNC ? 0x3AU : 0x2AU);
        return E_NOT_OK;
    }
    uint32 now;
    if (((mask & 1U) != 0U && buffers[0].size == 0U) || ((mask & 2U) != 0U && buffers[1].size == 0U) ||
        (api == SPI_ASYNC && (SystemCoreClock < 100U || !Delay_GetCycleCount(&now)))) {
        SchM_Exit(key);
        return Spi_Error(api, SPI_HW_ERROR);
    }
    synchronous = api == SPI_SYNC;
    reserved |= mask;
    canceled[seq] = false;
    results[seq] = SPI_SEQ_PENDING;
    for (uint8 i = 0U; i < SPI_JOB_COUNT; ++i) {
        if ((mask & (1U << i)) != 0U) {
            previous[i] = jobs[i];
            jobs[i] = SPI_JOB_QUEUED;
        }
    }
    status = SPI_BUSY;
    if (current == SPI_NONE) { Spi_Kick(); }
    SchM_Exit(key);
    return E_OK;
}

void Spi_Cancel(Spi_SequenceType seq)
{
    if (!Spi_Check(seq < SPI_SEQUENCE_COUNT, 0x0CU, SPI_SEQUENCE_ERROR)) { return; }
    uint32 key = SchM_Enter();
    if (results[seq] == SPI_SEQ_PENDING && !synchronous) {
        canceled[seq] = true;
        Spi_Kick();
    }
    SchM_Exit(key);
}

static void Spi_Notify(Spi_NotificationType callback)
{
    if (!synchronous && callback != NULL) {
        notifying = true;
        callback();
        notifying = false;
    }
}

static void Spi_EndSequence(uint8 seq, Spi_SeqResultType result)
{
    for (uint8 i = 0U; i < SPI_JOB_COUNT; ++i) {
        if ((masks[seq] & (1U << i)) != 0U && jobs[i] == SPI_JOB_QUEUED) { jobs[i] = previous[i]; }
    }
    reserved &= (uint8)~masks[seq];
    if (active == seq) { active = SPI_NONE; }
    results[seq] = result;
    if (reserved == 0U) { status = SPI_IDLE; }
    Spi_Notify(device.sequenceEnd[seq]);
    Spi_Kick();
}

static void Spi_StartJob(void)
{
    /* A linked sequence keeps ownership between its jobs. */
    if (active == SPI_NONE) {
        active = results[0] == SPI_SEQ_PENDING ? 0U : results[2] == SPI_SEQ_PENDING ? 2U : 1U;
    }
    current = (masks[active] & 1U) != 0U && jobs[0] == SPI_JOB_QUEUED ? 0U : 1U;
    jobs[current] = SPI_JOB_PENDING;
    if (current == 1U) { ibValid = false; }
    sent = 0U;
    received = 0U;
    spins = 0U;
    SPI_CR2 = buffers[current].size;
    SPI_IFCR = 0xBF8U;
    SPI_CR1 = SPI_SSI | SPI_ENABLE;
    if (device.select != NULL) { device.select(TRUE); }
    if (!synchronous) {
        (void)Delay_GetCycleCount(&lastProgress);
        if (mode == SPI_INTERRUPT_MODE) { SPI_IER = SPI_RXP | SPI_EOT | SPI_ERRORS; }
    }
    SPI_CR1 |= SPI_START;
}

static void Spi_EndJob(bool ok)
{
    const uint8 job = current;
    SPI_IER = 0U;
    if (!ok) {
        spiFailure[0] = ((uint32)sent << 16U) | received;
        spiFailure[1] = SPI_SR;
        spiFailure[2] = SPI_CR1;
    }
    SPI_CR1 = SPI_SSI;
    if (device.select != NULL) { device.select(FALSE); }
    if (!ok) { Spi_Configure(); }
    current = SPI_NONE;
    if (job == 1U) { ibValid = ok; }
    jobs[job] = ok ? SPI_JOB_OK : SPI_JOB_FAILED;
    if (!ok) {
        (void)Det_ReportRuntimeError(SPI_MODULE_ID, 0U, synchronous ? SPI_SYNC : SPI_ASYNC, SPI_HW_ERROR);
    }
    Spi_Notify(device.jobEnd[job]);
    if (!ok || canceled[active] || active != 2U || job == 1U) {
        Spi_EndSequence(active, !ok ? SPI_SEQ_FAILED : canceled[active] ? SPI_SEQ_CANCELED : SPI_SEQ_OK);
    } else {
        Spi_Kick();
    }
}

/* One execution context at a time. Any foreground mutation that can race
 * IRQ58 is protected by SchM. User notifications run outside those sections. */
static void Spi_Service(void)
{
    for (uint8 i = 0U; i < SPI_SEQUENCE_COUNT; ++i) {
        if (results[i] == SPI_SEQ_PENDING && canceled[i] && (i != active || current == SPI_NONE)) {
            Spi_EndSequence(i, SPI_SEQ_CANCELED);
            return;
        }
    }
    if (current == SPI_NONE) { Spi_StartJob(); }
    uint32 now = 0U;
    if (!synchronous && (!Delay_GetCycleCount(&now) || now - lastProgress >= SystemCoreClock / 100U)) {
        Spi_EndJob(false);
        return;
    }
    const Spi_Buffer *buffer = &buffers[current];
    for (uint8 step = 0U; step < SPI_POLL_STEPS; ++step) {
        uint32 flags = SPI_SR;
        if ((flags & SPI_ERRORS) != 0U || ++spins > SPI_SYNC_SPINS) {
            Spi_EndJob(false);
            return;
        }
        if ((flags & SPI_RXP) != 0U && received < sent) {
            uint8 data = SPI_RXDR;
            if (buffer->rx != NULL) { buffer->rx[received] = data; }
            ++received;
            lastProgress = now;
            spins = 0U;
        }
        if ((flags & SPI_TXP) != 0U && sent < buffer->size && (uint32)(sent - received) < SPI_DEPTH) {
            SPI_TXDR = buffer->tx == NULL ? device.fillByte : buffer->tx[sent];
            ++sent;
            lastProgress = now;
            spins = 0U;
        }
        if (received == buffer->size && (flags & SPI_EOT) != 0U) {
            Spi_EndJob(true);
            return;
        }
        /* Avoid starving peer IRQs while the next byte is still shifting. */
        if (spins != 0U && !synchronous) { break; }
    }
}

Std_ReturnType Spi_SyncTransmit(Spi_SequenceType seq)
{
    if (Spi_Submit(seq, SPI_SYNC) != E_OK) { return E_NOT_OK; }
    while (status == SPI_BUSY) { Spi_Service(); }
    synchronous = false;
    return results[seq] == SPI_SEQ_OK ? E_OK : E_NOT_OK;
}

Std_ReturnType Spi_AsyncTransmit(Spi_SequenceType seq)
{
    return Spi_Submit(seq, SPI_ASYNC);
}

void Spi_MainFunction_Handling(void)
{
    if (status != SPI_BUSY || synchronous || notifying) { return; }
    if (mode == SPI_POLLING_MODE) {
        Spi_Service();
    } else {
        /* Pend a service interrupt only for a stalled transfer. */
        uint32 key = SchM_Enter();
        uint32 now;
        if (current != SPI_NONE && (!Delay_GetCycleCount(&now) || now - lastProgress >= SystemCoreClock / 100U)) {
            Spi_Kick();
        }
        SchM_Exit(key);
    }
}

void SPI1_IRQHandler(void)
{
    if (mode == SPI_INTERRUPT_MODE && status == SPI_BUSY && !synchronous) { Spi_Service(); }
    __asm volatile ("dsb" ::: "memory");
}

void Spi_GetVersionInfo(Std_VersionInfoType *info)
{
    if (info == NULL) {
        (void)Det_ReportError(SPI_MODULE_ID, 0U, 9U, 0x10U);
        return;
    }
    *info = (Std_VersionInfoType){0U, SPI_MODULE_ID, 1U, 0U, 0U};
}
