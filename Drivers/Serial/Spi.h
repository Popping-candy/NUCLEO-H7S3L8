#ifndef SPI_H
#define SPI_H
#include "Std_Types.h"

#define SPI_MODULE_ID 83U
#define SPI_JOB_COUNT 2U
#define SPI_SEQUENCE_COUNT 3U
#define SPI_IB_SIZE 16U

typedef uint8 Spi_HWUnitType;
typedef uint8 Spi_ChannelType;
typedef uint8 Spi_SequenceType;
typedef uint8 Spi_JobType;
typedef uint8 Spi_DataBufferType;
typedef uint16 Spi_NumberOfDataType;
typedef enum { SPI_UNINIT, SPI_IDLE, SPI_BUSY } Spi_StatusType;
typedef enum { SPI_SEQ_OK, SPI_SEQ_PENDING, SPI_SEQ_FAILED, SPI_SEQ_CANCELED } Spi_SeqResultType;
#define SPI_SEQ_CANCELLED SPI_SEQ_CANCELED
typedef enum { SPI_POLLING_MODE, SPI_INTERRUPT_MODE } Spi_AsyncModeType;
typedef void (*Spi_NotificationType)(void);
typedef enum { SPI_JOB_OK, SPI_JOB_PENDING, SPI_JOB_FAILED, SPI_JOB_QUEUED } Spi_JobResultType;
typedef struct {
    uint8 mode; /* bit 1 CPOL, bit 0 CPHA */
    uint8 dividerCode; /* 0..7: /2 ... /256 */
    uint8 fillByte;
    void (*select)(boolean active);
    Spi_NotificationType jobEnd[SPI_JOB_COUNT];
    Spi_NotificationType sequenceEnd[SPI_SEQUENCE_COUNT];
} Spi_ConfigType;

void Spi_Init(const Spi_ConfigType *config);
Std_ReturnType Spi_DeInit(void);
Std_ReturnType Spi_WriteIB(Spi_ChannelType channel, const Spi_DataBufferType *source);
Std_ReturnType Spi_ReadIB(Spi_ChannelType channel, Spi_DataBufferType *target);
Std_ReturnType Spi_SetupEB(Spi_ChannelType channel, const Spi_DataBufferType *source,
                           Spi_DataBufferType *target, Spi_NumberOfDataType length);
Std_ReturnType Spi_SyncTransmit(Spi_SequenceType sequence);
Std_ReturnType Spi_AsyncTransmit(Spi_SequenceType sequence);
Std_ReturnType Spi_SetAsyncMode(Spi_AsyncModeType mode);
void Spi_Cancel(Spi_SequenceType sequence);
Spi_StatusType Spi_GetHWUnitStatus(Spi_HWUnitType unit);
Spi_StatusType Spi_GetStatus(void);
Spi_SeqResultType Spi_GetSequenceResult(Spi_SequenceType sequence);
Spi_JobResultType Spi_GetJobResult(Spi_JobType job);
void Spi_GetVersionInfo(Std_VersionInfoType *info);
#endif
