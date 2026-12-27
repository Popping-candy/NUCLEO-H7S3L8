#ifndef CAN_H
#define CAN_H
#include "Std_Types.h"
#define CAN_MODULE_ID 80U
#define CAN_BUSY 2U
#define CAN_FD_ID 0x40000000U
#define CAN_FD_PADDING 0xCCU
#define CAN_EXTENDED_ID 0x80000000U

typedef uint32 Can_IdType;
typedef uint16 Can_HwHandleType;
typedef uint16 PduIdType;
typedef enum { CAN_CS_UNINIT, CAN_CS_STARTED, CAN_CS_STOPPED, CAN_CS_SLEEP } Can_ControllerStateType;
typedef enum { CAN_ERRORSTATE_ACTIVE, CAN_ERRORSTATE_PASSIVE, CAN_ERRORSTATE_BUSOFF } Can_ErrorStateType;
typedef enum { CAN_CLASSIC, CAN_FD, CAN_FD_BRS } Can_FrameMode;
typedef struct {
    PduIdType swPduHandle;
    uint8 length;
    Can_IdType id;
    uint8 *sdu;
} Can_PduType;
typedef struct {
    void (*txConfirmation)(PduIdType handle);
    void (*rxIndication)(Can_IdType id, const uint8 *data, uint8 length);
    void (*modeIndication)(Can_ControllerStateType mode);
    Can_FrameMode frameMode;
} Can_ConfigType;

/* FDCAN1 internal loopback, 500 kbit/s nominal, 2 Mbit/s data with BRS. No pin mux or external bus traffic. */
void Can_Init(const Can_ConfigType *config);
void Can_DeInit(void);
Std_ReturnType Can_SetControllerMode(uint8 controller, Can_ControllerStateType transition);
Std_ReturnType Can_GetControllerMode(uint8 controller, Can_ControllerStateType *mode);
Std_ReturnType Can_GetControllerErrorState(uint8 controller, Can_ErrorStateType *state);
Std_ReturnType Can_GetControllerRxErrorCounter(uint8 controller, uint8 *counter);
Std_ReturnType Can_GetControllerTxErrorCounter(uint8 controller, uint8 *counter);
Std_ReturnType Can_Write(Can_HwHandleType hth, const Can_PduType *pdu);
void Can_MainFunction_Mode(void);
void Can_MainFunction_Write(void);
void Can_MainFunction_Read(void);
void Can_GetVersionInfo(Std_VersionInfoType *info);
#endif
