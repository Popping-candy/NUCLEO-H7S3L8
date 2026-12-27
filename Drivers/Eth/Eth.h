#ifndef ETH_H
#define ETH_H
#include "Std_Types.h"

#define ETH_MODULE_ID 88U
#define ETH_MAX_PAYLOAD 1500U
typedef uint8 Eth_DataType;
typedef uint16 Eth_FrameType;
typedef uint32 Eth_BufIdxType;
typedef enum { ETH_MODE_DOWN, ETH_MODE_ACTIVE } Eth_ModeType;
typedef enum { BUFREQ_OK, BUFREQ_E_NOT_OK, BUFREQ_E_BUSY, BUFREQ_E_OVFL } BufReq_ReturnType;
typedef enum { ETH_RECEIVED, ETH_NOT_RECEIVED, ETH_RECEIVED_MORE_DATA_AVAILABLE } Eth_RxStatusType;
typedef struct {
    uint8 address[6];
    void (*txConfirmation)(Eth_BufIdxType index, Std_ReturnType result);
    void (*rxIndication)(Eth_FrameType type, const uint8 *source, const uint8 *payload, uint16 length);
} Eth_ConfigType;

/* MAC loopback only. DMA uses AXI SRAM with D-cache disabled. */
void Eth_Init(const Eth_ConfigType *config);
Std_ReturnType Eth_SetControllerMode(uint8 controller, Eth_ModeType mode);
Std_ReturnType Eth_GetControllerMode(uint8 controller, Eth_ModeType *mode);
void Eth_GetPhysAddr(uint8 controller, uint8 *address);
BufReq_ReturnType Eth_ProvideTxBuffer(uint8 controller, uint8 priority, Eth_BufIdxType *index,
                                     Eth_DataType **data, uint16 *length);
/* Project extension. Releases a reservation before DMA submission only. */
Std_ReturnType Eth_CancelTxBuffer(uint8 controller, Eth_BufIdxType index);
Std_ReturnType Eth_Transmit(uint8 controller, Eth_BufIdxType index, Eth_FrameType type,
                            boolean confirm, uint16 length, const uint8 *destination);
void Eth_TxConfirmation(uint8 controller);
void Eth_Receive(uint8 controller, uint8 queue, Eth_RxStatusType *status);
void Eth_GetVersionInfo(Std_VersionInfoType *info);
#endif
