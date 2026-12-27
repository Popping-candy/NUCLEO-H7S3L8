/* Deliberately repeatable. GCC section attributes must be attached to each
 * declaration between a matched START and STOP pair. */
#if (defined(EFLS_START_SEC_CODE_RAM) + defined(EFLS_STOP_SEC_CODE_RAM) + \
     defined(MCU_START_SEC_VAR_CLEARED_32) + defined(MCU_STOP_SEC_VAR_CLEARED_32) + \
     defined(ETH_START_SEC_VAR_CLEARED_DMA) + defined(ETH_STOP_SEC_VAR_CLEARED_DMA) + \
     defined(CDD_FAULT_START_SEC_VAR_NO_INIT_32) + defined(CDD_FAULT_STOP_SEC_VAR_NO_INIT_32)) != 1
#error "MemMap requires exactly one recognized section request"
#endif

#if defined(EFLS_START_SEC_CODE_RAM) || defined(ETH_START_SEC_VAR_CLEARED_DMA) || \
    defined(MCU_START_SEC_VAR_CLEARED_32) || \
    defined(CDD_FAULT_START_SEC_VAR_NO_INIT_32)
#ifdef MCAL_SECTION
#error "Nested MemMap sections"
#endif
#if defined(EFLS_START_SEC_CODE_RAM)
#undef EFLS_START_SEC_CODE_RAM
#define MCAL_RAM_CODE_OPEN
#define MCAL_SECTION __attribute__((section(".RamFunc"), noinline))
#elif defined(MCU_START_SEC_VAR_CLEARED_32)
#undef MCU_START_SEC_VAR_CLEARED_32
#define MCAL_MCU_OPEN
#define MCAL_SECTION __attribute__((section(".mcal_ram"), aligned(32)))
#elif defined(ETH_START_SEC_VAR_CLEARED_DMA)
#undef ETH_START_SEC_VAR_CLEARED_DMA
#define MCAL_DMA_OPEN
#define MCAL_SECTION __attribute__((section(".mcal_dma"), aligned(32)))
#else
#undef CDD_FAULT_START_SEC_VAR_NO_INIT_32
#define MCAL_FAULT_OPEN
#define MCAL_SECTION __attribute__((section(".fault_record"), aligned(8)))
#endif
#else
#if defined(EFLS_STOP_SEC_CODE_RAM) && defined(MCAL_RAM_CODE_OPEN)
#undef EFLS_STOP_SEC_CODE_RAM
#undef MCAL_RAM_CODE_OPEN
#elif defined(MCU_STOP_SEC_VAR_CLEARED_32) && defined(MCAL_MCU_OPEN)
#undef MCU_STOP_SEC_VAR_CLEARED_32
#undef MCAL_MCU_OPEN
#elif defined(ETH_STOP_SEC_VAR_CLEARED_DMA) && defined(MCAL_DMA_OPEN)
#undef ETH_STOP_SEC_VAR_CLEARED_DMA
#undef MCAL_DMA_OPEN
#elif defined(CDD_FAULT_STOP_SEC_VAR_NO_INIT_32) && defined(MCAL_FAULT_OPEN)
#undef CDD_FAULT_STOP_SEC_VAR_NO_INIT_32
#undef MCAL_FAULT_OPEN
#else
#error "MemMap STOP does not match START"
#endif
#undef MCAL_SECTION
#endif
