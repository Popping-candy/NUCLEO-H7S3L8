#include "Board_Drivers.h"
#include "Dio.h"
#include "Port.h"

static void SelectSpi1(boolean active)
{
    Dio_WriteChannel(BOARD_PIN_CS, active ? STD_LOW : STD_HIGH);
}

const Spi_ConfigType Board_SpiConfig = {
    .mode = BOARD_SPI_MODE, .dividerCode = BOARD_SPI_DIV, .fillByte = BOARD_SPI_FILL, .select = SelectSpi1
};

Std_ReturnType Board_InitSpi1(void)
{
    static const Port_PinConfigType dio[] = {
        {BOARD_PIN_CS, PORT_PIN_OUT, PORT_PULL_UP, STD_HIGH, FALSE},
        {BOARD_PIN_LD1, PORT_PIN_OUT, PORT_PULL_NONE, STD_LOW, FALSE},
        {BOARD_PIN_LD2, PORT_PIN_OUT, PORT_PULL_NONE, STD_LOW, FALSE},
        {BOARD_PIN_LD3, PORT_PIN_OUT, PORT_PULL_NONE, STD_LOW, FALSE},
        {BOARD_PIN_B2, PORT_PIN_IN, PORT_PULL_UP, STD_LOW, FALSE}
    };
    static const Port_ConfigType config = {dio, sizeof dio / sizeof dio[0]};
    static const Port_AlternatePinConfigType pins[] = {
        {BOARD_PIN_SCK, 5U, PORT_PULL_NONE, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL},
        {BOARD_PIN_MISO, 5U, PORT_PULL_UP, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL},
        {BOARD_PIN_MOSI, 5U, PORT_PULL_NONE, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL}
    };
    if (Spi_GetStatus() != SPI_UNINIT) {
        return E_NOT_OK;
    }
    if (!Port_TryInit(&config) || !Port_ConfigureAlternate(pins, 3U)) {
        return E_NOT_OK;
    }
    Spi_Init(&Board_SpiConfig);
    return Spi_GetStatus() == SPI_IDLE ? E_OK : E_NOT_OK;
}
