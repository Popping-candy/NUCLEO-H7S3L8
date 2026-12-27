# Only public headers are part of the ABI. The source bundle also contains
# register definitions, startup, linker templates, examples and board tests.
install(TARGETS H7Drivers ARCHIVE DESTINATION lib)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/generated/BoardValues.arxml"
              "${CMAKE_CURRENT_BINARY_DIR}/generated/BoardValues.trace.json" DESTINATION config)
install(DIRECTORY Inc/ DESTINATION include FILES_MATCHING PATTERN "*.h"
        PATTERN "Mcal_Irq.h" EXCLUDE PATTERN "Mcal_Xip.h" EXCLUDE)
install(FILES Drivers/Cdd_Fault/Cdd_Fault.h Drivers/Cdd_Rtc/Cdd_Rtc.h Drivers/Cdd_Record/Cdd_Record.h Board/Board_Drivers.h Board/NucleoConsole.h Board/NucleoXspi.h
        Drivers/Gpio/Gpio_Pins.h
        "${CMAKE_CURRENT_BINARY_DIR}/generated/Driver_Cfg.h"
        "${CMAKE_CURRENT_BINARY_DIR}/generated/MemoryLayout.h" DESTINATION include)
foreach(module Adc Can Eth Mem Fls Serial Timer Services Cdd_Lan8742 Cdd_Vcp)
  install(DIRECTORY Drivers/${module}/ DESTINATION include FILES_MATCHING
          PATTERN "*.h" PATTERN "*_Reg.h" EXCLUDE)
endforeach()
foreach(module Mcu Port Dio Delay Uart Xspi Cdd_Nor Efls)
  install(DIRECTORY Drivers/${module}/hal/ DESTINATION include FILES_MATCHING PATTERN "*.h")
endforeach()
