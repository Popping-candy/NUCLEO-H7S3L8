#include "Cdd_Vcp.h"
#include "Delay.h"
#include "Det.h"
#include "Mcu.h"
#include "NucleoConsole.h"
#include "Port.h"
#include "Wdg.h"

#define RCC_RSR (*(volatile uint32 *)0x58024530U)
#define IWDGRSTF (1UL << 26U)
#define RMVF (1UL << 16U)

int main(void)
{
    const Wdg_ConfigType cfg = {WDGIF_SLOW_MODE, 1000U, 100U, 500U};
    Det_Init(NULL);
    Det_Start();
    Mcu_Init(&Mcu_Config);
    Port_Init(&Port_Config);
    if (!Delay_Init() || Cdd_Vcp_Init(115200U) != UART_OK) {
        for (;;) {}
    }
    bool reset = (Mcu_GetResetRawValue() & IWDGRSTF) != 0U &&
                 Mcu_GetResetReason() == MCU_WATCHDOG_RESET;
    RCC_RSR = RMVF;
    if (reset) {
        (void)Nucleo_WriteText("IWDG reset detected\r\n");
    }
    (void)Nucleo_WriteText("Wdg ready\r\n");
    uint8 command;
    while (Uart_ReadByte(&command, 0U) != UART_OK || command != 0x57U) {}
    Wdg_Init(&cfg);
    if (Wdg_SetMode(WDGIF_FAST_MODE) != E_OK || Det_GetCount() != 0U) {
        (void)Nucleo_WriteText("Wdg failed\r\n");
        for (;;) {}
    }
    for (uint8 i = 0U; i < 10U; ++i) {
        Wdg_SetTriggerCondition(100U);
        (void)Delay_Ms(40U);
    }
    (void)Nucleo_WriteText("Wdg serviced\r\n");
    Wdg_SetTriggerCondition(0U);
    for (;;) {}
}
