find_program(NODE_EXECUTABLE NAMES node nodejs REQUIRED)
set(driverConfig "${CMAKE_CURRENT_SOURCE_DIR}/Board/DriverConfig.json")
set(configGenerator "${CMAKE_CURRENT_SOURCE_DIR}/tools/configure-drivers.cjs")
set(ecucGenerator "${CMAKE_CURRENT_SOURCE_DIR}/tools/ecuc.cjs")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Board/MemoryLayout.json" "${CMAKE_CURRENT_SOURCE_DIR}/Board/DriverConfig.schema.json" "${driverConfig}" "${configGenerator}" "${ecucGenerator}")
execute_process(COMMAND "${NODE_EXECUTABLE}" "${configGenerator}" "${driverConfig}"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/Driver_Cfg.h" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${NODE_EXECUTABLE}" "${ecucGenerator}" "${driverConfig}"
  "${CMAKE_CURRENT_BINARY_DIR}/generated" COMMAND_ERROR_IS_FATAL ANY)

# One archive per image. Keep the application, vector table and startup outside it.
add_library(H7Drivers STATIC
  Board/NucleoConsole.c Board/NucleoXspi.c Board/Port_PBcfg.c Board/Board_Drivers.c Board/Board_Spi.c
  Drivers/Cdd_Fault/Cdd_Fault.c
  Drivers/Cdd_Record/Cdd_Record.c Drivers/Cdd_Rtc/Cdd_Rtc.c
  Drivers/Eth/Eth.c Drivers/Serial/Spi.c Drivers/Serial/Cdd_I2c.c
  Drivers/Cdd_Vcp/Cdd_Vcp.c Drivers/Adc/Adc.c Drivers/Can/Can.c Drivers/Cdd_Lan8742/Cdd_Lan8742.c
  Drivers/Timer/Ocu.c Drivers/Timer/Gpt.c Drivers/Timer/Pwm.c Drivers/Timer/Icu.c Drivers/Timer/Wdg.c
  Drivers/Services/Det.c Drivers/Services/Crc.c Drivers/Services/Crc_Hw.c
  Drivers/Gpio/Gpio_Pins.c
  Drivers/Mcu/drv/Mcu_System.c
  Drivers/Mem/Mem.c Drivers/Efls/reg/Efls_Reg.c Drivers/Fls/hal/Fls.c
)
target_include_directories(H7Drivers PUBLIC Inc Board Drivers/Cdd_Fault Drivers/Cdd_Rtc Drivers/Cdd_Record Drivers/Eth Drivers/Serial Drivers/Adc
  Drivers/Cdd_Vcp Drivers/Cdd_Lan8742 Drivers/Can Drivers/Mem Drivers/Fls/hal Drivers/Timer Drivers/Gpio Drivers/Services
  "${CMAKE_CURRENT_BINARY_DIR}/generated" PRIVATE Drivers/Gpio/reg)
foreach(module Mcu Port Dio Delay Uart Xspi Cdd_Nor Efls)
  target_sources(H7Drivers PRIVATE Drivers/${module}/hal/${module}.c Drivers/${module}/drv/${module}_Drv.c)
  target_include_directories(H7Drivers PUBLIC Drivers/${module}/hal
    PRIVATE Drivers/${module}/drv Drivers/${module}/reg)
endforeach()
target_compile_options(H7Drivers PRIVATE ${CPU_FLAGS} -Wall -Wextra -Wpedantic -Werror
  -std=c11 -fstack-usage -g3 $<$<CONFIG:Release>:-Os>)
target_link_libraries(${PROJECT_NAME} PRIVATE H7Drivers)
target_sources(${PROJECT_NAME} PRIVATE Board/NucleoDemo.c)

option(DRIVER_ANALYSIS "Enable GCC static analyzer for the driver package" OFF)
if(DRIVER_ANALYSIS)
  target_compile_options(H7Drivers PRIVATE -fanalyzer -Wshadow -Wformat=2 -Wundef -Wcast-align -Wstrict-prototypes)
endif()

option(DET_STOP_ON_ERROR "Halt the calling context on development errors" OFF)
if(DET_STOP_ON_ERROR)
  target_compile_definitions(H7Drivers PRIVATE DET_STOP_ON_ERROR=1)
endif()

if(FIRMWARE_IMAGE STREQUAL "AppA")
  target_compile_definitions(H7Drivers PRIVATE MCAL_XIP_IMAGE=1)
endif()

option(STACK_ANALYSIS "Emit GCC per-function stack and call edges" OFF)
if(STACK_ANALYSIS)
  target_compile_options(H7Drivers PRIVATE -fcallgraph-info=su)
  target_compile_options(${PROJECT_NAME} PRIVATE $<$<COMPILE_LANGUAGE:C>:-fcallgraph-info=su>)
endif()
