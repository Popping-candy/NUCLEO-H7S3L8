#include "Delay.h"
#include "Mcu.h"
#include "Det.h"
#include "NucleoConsole.h"
#include "NucleoDemo.h"

#define APP_ICSR (*(volatile uint32 *)(uintptr_t)0xE000ED04U)
#define APP_PENDSV_SET (1U << 28U)
#define APP_DATA_CANARY 0x48375333U

/* 保留对两种 RAM 初始状态的实际读取，PendSV 同时验证外存向量表。 */
static volatile uint32 appData = APP_DATA_CANARY;
static volatile uint32 appInterruptCount;
static volatile bool appDataOk;
static volatile bool appBssOk;

void PendSV_Handler(void)
{
    ++appInterruptCount;
}

static void App_PrintClock(void)
{
    char digits[11];
    char *position = digits + sizeof digits;
    uint32 hz = SystemCoreClock;
    *--position = '\0';
    do {
        *--position = (char)('0' + (hz % 10U));
        hz /= 10U;
    } while (hz != 0U);
    (void)Nucleo_WriteText("App A: core Hz=");
    (void)Nucleo_WriteText(position);
    (void)Nucleo_WriteText("\r\n");
}

extern bool App_EnableXipCache(void);

int main(void)
{
    appDataOk = appData == APP_DATA_CANARY;
    appBssOk = appInterruptCount == 0U;

    /* 读取并接管 Hboot1 留下的 RCC，外存取指期间不切换 PLL。 */
    bool cacheReady = App_EnableXipCache();
    Det_Init(NULL);
    Det_Start();
    Mcu_Init(&Mcu_Config);
#if defined(XIP_GUARD_TEST)
    extern bool Test_XipGuard(void);
    bool guarded = Test_XipGuard();
    Det_Init(NULL);
    Det_Start();
#endif
    NucleoDemo_Init();
    __asm volatile ("cpsie i" ::: "memory");
    APP_ICSR = APP_PENDSV_SET;
    __asm volatile ("dsb\n\tisb" ::: "memory");
    App_PrintClock();
#if defined(XIP_GUARD_TEST)
    (void)Nucleo_WriteText(guarded ? "XIP guard OK\r\n" : "XIP guard FAILED\r\n");
#endif
    (void)Nucleo_WriteText(cacheReady ? "App A: I-cache ON\r\n" : "App A: I-cache OFF\r\n");
    if (!appDataOk || !appBssOk || appInterruptCount != 1U) {
        (void)Nucleo_WriteText("App A: startup self-test FAILED\r\n");
        for (;;) {}
    }
    (void)Nucleo_WriteText("App A: .data, .bss, PendSV OK\r\n");
    NucleoDemo_Run();
}
