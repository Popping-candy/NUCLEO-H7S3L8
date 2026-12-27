#include <stddef.h>
#include "Dio.h"
#include "Dio_Drv.h"
#include "Port_Drv.h"
#include "Det.h"
#include "SchM.h"

enum { DIO_LD1_BIT = DioConf_DioChannel_LD1 % 16U };

const Dio_ChannelGroupType Dio_Ld1Group = {
    .mask = 1U << DIO_LD1_BIT,
    .offset = DIO_LD1_BIT,
    .port = (Dio_PortType)(DioConf_DioChannel_LD1 / 16U)
};

static bool Dio_ValidChannel(Dio_ChannelType id, uint8 api)
{
    uint32 key = SchM_Enter();
    bool valid = Gpio_PinExists(id) &&
        (Port_DrvConfiguredPins(Gpio_PinPort(id)) & Gpio_PinBit(id)) != 0U;
    SchM_Exit(key);
    if (!valid) {
        (void)Det_ReportError(DIO_MODULE_ID, 0U, api, 0x0AU);
    }
    return valid;
}

static bool Dio_ValidPort(Dio_PortType port, uint8 api)
{
    if (Gpio_PackageMask(port) == 0U || Port_DrvConfiguredPins(port) == 0U) {
        (void)Det_ReportError(DIO_MODULE_ID, 0U, api, 0x14U);
        return false;
    }
    return true;
}

Dio_LevelType Dio_ReadChannel(Dio_ChannelType ChannelId)
{
    if (!Dio_ValidChannel(ChannelId, 0U)) {
        return 0U;
    }
    return Dio_DrvReadChannel(ChannelId);
}

void Dio_WriteChannel(Dio_ChannelType ChannelId, Dio_LevelType Level)
{
    if (!Dio_ValidChannel(ChannelId, 1U)) {
        return;
    }
    Dio_DrvWriteChannel(ChannelId, Level);
}

Dio_PortLevelType Dio_ReadPort(Dio_PortType PortId)
{
    if (!Dio_ValidPort(PortId, 2U)) {
        return 0U;
    }
    return Dio_DrvReadPort(PortId);
}

void Dio_WritePort(Dio_PortType PortId, Dio_PortLevelType Level)
{
    if (!Dio_ValidPort(PortId, 3U)) {
        return;
    }
    Dio_DrvWritePort(PortId, Level, UINT16_MAX);
}

Dio_PortLevelType Dio_ReadChannelGroup(const Dio_ChannelGroupType *ChannelGroupIdPtr)
{
    if (ChannelGroupIdPtr != &Dio_Ld1Group ||
        (Port_DrvConfiguredPins(Dio_Ld1Group.port) & Dio_Ld1Group.mask) != Dio_Ld1Group.mask) {
        (void)Det_ReportError(DIO_MODULE_ID, 0U, 4U, 0x1FU);
        return 0U;
    }
    return Dio_DrvReadGroup(ChannelGroupIdPtr);
}

void Dio_WriteChannelGroup(const Dio_ChannelGroupType *ChannelGroupIdPtr,
                           Dio_PortLevelType Level)
{
    if (ChannelGroupIdPtr != &Dio_Ld1Group ||
        (Port_DrvConfiguredPins(Dio_Ld1Group.port) & Dio_Ld1Group.mask) != Dio_Ld1Group.mask) {
        (void)Det_ReportError(DIO_MODULE_ID, 0U, 5U, 0x1FU);
        return;
    }
    Dio_DrvWriteGroup(ChannelGroupIdPtr, Level);
}

Dio_LevelType Dio_FlipChannel(Dio_ChannelType ChannelId)
{
    if (!Dio_ValidChannel(ChannelId, 0x11U)) {
        return 0U;
    }
    return Dio_DrvFlipChannel(ChannelId);
}

void Dio_MaskedWritePort(Dio_PortType PortId, Dio_PortLevelType Level,
                         Dio_PortLevelType Mask)
{
    if (!Dio_ValidPort(PortId, 0x13U)) {
        return;
    }
    Dio_DrvWritePort(PortId, Level, Mask);
}

void Dio_GetVersionInfo(Std_VersionInfoType *VersionInfo)
{
    if (VersionInfo != NULL) {
        *VersionInfo = (Std_VersionInfoType){0U, DIO_MODULE_ID, 1U, 0U, 0U};
    } else {
        (void)Det_ReportError(DIO_MODULE_ID, 0U, 0x12U, 0x20U);
    }
}
