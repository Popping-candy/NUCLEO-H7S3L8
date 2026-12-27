#include "Cdd_Vcp.h"
#include "NucleoConsole.h"
#include "Det.h"

#define VCP_MODULE_ID 0xF101U
#define VCP_BUDGET 16U
typedef struct {
    uint8 bytes[CDD_VCP_CAPACITY];
    uint16 head, count;
} Queue;

static Queue rx, tx;
static Cdd_Vcp_Stats stats;
static bool ready;

static void Push(Queue *q, uint8 value)
{
    q->bytes[(q->head + q->count) % CDD_VCP_CAPACITY] = value;
    ++q->count;
}

static void Pop(Queue *q)
{
    q->head = (q->head + 1U) % CDD_VCP_CAPACITY;
    --q->count;
}

Uart_ResultType Cdd_Vcp_Init(uint32 baud)
{
    ready = false;
    if (!Nucleo_ConfigureVcpPins()) {
        return UART_INVALID_ARGUMENT;
    }
    Uart_ResultType result = Uart_Init(baud);
    if (result == UART_OK) {
        rx.head = rx.count = 0U;
        tx.head = tx.count = 0U;
        stats = (Cdd_Vcp_Stats){0};
        ready = true;
    }
    return result;
}

Std_ReturnType Cdd_Vcp_Write(const uint8 *bytes, uint16 count)
{
    if (!ready || bytes == NULL || count == 0U || count > CDD_VCP_CAPACITY - tx.count) {
        return E_NOT_OK;
    }
    for (uint16 i = 0U; i < count; ++i) {
        Push(&tx, bytes[i]);
    }
    return E_OK;
}

Std_ReturnType Cdd_Vcp_Read(uint8 *byte)
{
    if (!ready || byte == NULL || rx.count == 0U) {
        return E_NOT_OK;
    }
    *byte = rx.bytes[rx.head];
    Pop(&rx);
    return E_OK;
}

void Cdd_Vcp_MainFunction(void)
{
    if (!ready) {
        return;
    }
    for (uint8 i = 0U; i < VCP_BUDGET; ++i) {
        uint8 value;
        Uart_ResultType result = Uart_ReadByte(&value, 0U);
        if (result == UART_TIMEOUT) {
            break;
        }
        if (result != UART_OK) {
            ++stats.lineErrors;
            (void)Det_ReportRuntimeError(VCP_MODULE_ID, 0U, 1U, 1U);
            break;
        }
        ++stats.received;
        if (rx.count < CDD_VCP_CAPACITY) {
            Push(&rx, value);
        } else {
            ++stats.overruns;
        }
    }
    for (uint8 i = 0U; i < VCP_BUDGET && tx.count != 0U; ++i) {
        if (Uart_WriteByte(tx.bytes[tx.head], 0U) != UART_OK) {
            break;
        }
        ++stats.transmitted;
        Pop(&tx);
    }
}

Cdd_Vcp_Stats Cdd_Vcp_GetStats(void)
{
    Cdd_Vcp_Stats snapshot = stats;
    snapshot.rxPending = rx.count;
    snapshot.txPending = tx.count;
    return snapshot;
}
