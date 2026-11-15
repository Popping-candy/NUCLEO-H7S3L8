#include <stddef.h>
#include "BootImage.h"
#include "BootMemory.h"
#include "Delay.h"
#include "Dio.h"
#include "Fls.h"
#include "Mcu.h"
#include "NucleoConsole.h"
#include "Port.h"
#include "Uart.h"

#define CORE_REG(address) (*(volatile uint32 *)(uintptr_t)(address))
#define SCB_ICTR    CORE_REG(0xE000E004U)
#define SCB_ICSR    CORE_REG(0xE000ED04U)
#define SYSTICK_CTL CORE_REG(0xE000E010U)
#define SYSTICK_VAL CORE_REG(0xE000E018U)
#define NVIC_ICER(index) CORE_REG(0xE000E180U + 4U * (index))
#define NVIC_ICPR(index) CORE_REG(0xE000E280U + 4U * (index))

extern _Noreturn void BootJump_Enter(uint32 vtor, uint32 msp, uint32 reset);

typedef enum {
    HBOOT_RUNNING, HBOOT_DELAY, HBOOT_BUTTON, HBOOT_FLS, HBOOT_IMAGE, HBOOT_XIP,
    HBOOT_HANDOFF
} Hboot_Stage;

static volatile Hboot_Stage hbootStage;
static volatile uint32 hbootDetail;
static bool console;

static void Hboot_Message(const char *text)
{
    if (console) {
        console = Nucleo_WriteText(text);
    }
}

static __attribute__((noinline)) _Noreturn void Hboot_Stop(Hboot_Stage stage, uint32 detail,
                                                           const char *reason)
{
    hbootDetail = detail;
    hbootStage = stage;
    Dio_WriteChannel(DioConf_DioChannel_LD3, STD_HIGH);
    Hboot_Message("Hboot1: stay: ");
    Hboot_Message(reason);
    Hboot_Message("\r\n");
    for (;;) {}
}

static const char *Hboot_ImageReason(BootImage_Result result)
{
    switch (result) {
    case BOOT_IMAGE_READ_ERROR:   return "NOR read";
    case BOOT_IMAGE_EMPTY:        return "empty slot A";
    case BOOT_IMAGE_FORMAT:       return "header format";
    case BOOT_IMAGE_HEADER_CRC:   return "header CRC";
    case BOOT_IMAGE_RANGE:        return "payload range";
    case BOOT_IMAGE_VECTOR:       return "App vector";
    case BOOT_IMAGE_PAYLOAD_CRC:  return "payload CRC";
    case BOOT_IMAGE_MAP_MISMATCH: return "mapped vector";
    default:                      return "image";
    }
}

static void Hboot_ClearInterrupts(void)
{
    __asm volatile ("cpsid i" ::: "memory");
    SYSTICK_CTL = 0U;
    SYSTICK_VAL = 0U;
    SCB_ICSR = (1U << 27U) | (1U << 25U); /* PENDSVCLR、PENDSTCLR */
    const uint32 count = (SCB_ICTR & 0xFU) + 1U;
    for (uint32 index = 0U; index < count; ++index) {
        NVIC_ICER(index) = UINT32_MAX;
        NVIC_ICPR(index) = UINT32_MAX;
    }
}

int main(void)
{
    BootMemory_BlockWindow();
    Mcu_Init();
    if (Mcu_InitClock(MCU_CLOCK_PLL1_600MHZ) == MCU_CLOCK_OK) {
        (void)Mcu_DistributePllClock();
    }
    Port_Init(NULL);
    if (!Delay_Init()) {
        Hboot_Stop(HBOOT_DELAY, 0U, "DWT");
    }
    console = Nucleo_ConfigureVcpPins() && Uart_Init(115200U) == UART_OK;
    Hboot_Message("Hboot1: slot A\r\n");
    if (Dio_ReadChannel(DioConf_DioChannel_B2) == STD_LOW &&
        Delay_Ms(20U) && Dio_ReadChannel(DioConf_DioChannel_B2) == STD_LOW) {
        Hboot_Stop(HBOOT_BUTTON, 0U, "B2");
    }

    const Fls_ResultType fls = Fls_Init();
    if (fls != FLS_OK) {
        Hboot_Stop(HBOOT_FLS, (uint32)fls, "NOR init");
    }
    BootImage image;
    BootImage_Result check = BootImage_ValidateA(&image);
    if (check != BOOT_IMAGE_OK) {
        Hboot_Stop(HBOOT_IMAGE, (uint32)check, Hboot_ImageReason(check));
    }
    const Fls_ResultType mapped = Fls_EnableMappedRead();
    if (mapped != FLS_OK) {
        Hboot_Stop(HBOOT_XIP, (uint32)mapped, "XSPI2 mapping");
    }
    BootMemory_AllowAppA();
    check = BootImage_CheckMapped(&image);
    if (check != BOOT_IMAGE_OK) {
        Hboot_Stop(HBOOT_XIP, (uint32)check, Hboot_ImageReason(check));
    }

    Hboot_Message("Hboot1: CRC OK, XIP vector OK, jump\r\n");
    if (console) {
        (void)Uart_FlushTx(10U);
    }
    hbootStage = HBOOT_HANDOFF;
    Hboot_ClearInterrupts();
    BootJump_Enter(image.vtor, image.msp, image.reset);
}
