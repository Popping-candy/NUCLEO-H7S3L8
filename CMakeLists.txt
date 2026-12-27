# Set the minimum version of CMake that can be used
cmake_minimum_required(VERSION 3.20)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)
set(CMAKE_C_COMPILER_FORCED TRUE)
set(CMAKE_CXX_COMPILER_FORCED TRUE)

# Set target definition variables required by the toolchain file
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/target.cmake)

# Set the toolchain file for cross-compilation
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/gcc-arm-none-eabi.cmake)

# Project definition
project(NUCLEO-H7S3L8)

# Enable CMake support for ASM and C/CPP languages
enable_language(C CXX ASM)

set(PROJECT_NAME NUCLEO-H7S3L8)

option(FAULT_BOARD_TEST "Run isolated fault capture test" OFF)
option(EFLS_BOARD_TEST "Build the on-target Efls regression entry point" OFF)
option(FLS_BOARD_TEST "Build the on-target Fls regression entry point" OFF)
option(MCAL_BOARD_TEST "Run driver integration tests" OFF)
option(WDG_BOARD_TEST "Run IWDG reset test" OFF)
include(cmake/image.cmake)
add_executable(${PROJECT_NAME})
set_target_properties(${PROJECT_NAME} PROPERTIES OUTPUT_NAME "${IMAGE_NAME}")

# Include additional CMake files for flags, components, and files
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/flags.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/components.cmake)
if(FAULT_BOARD_TEST OR WDG_BOARD_TEST OR MCAL_BOARD_TEST OR EFLS_BOARD_TEST OR FLS_BOARD_TEST OR NOT FIRMWARE_IMAGE STREQUAL "Internal")
  target_compile_options(${PROJECT_NAME} PRIVATE $<$<COMPILE_LANGUAGE:C>:-g3>)
endif()
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/files.cmake)

include(cmake/drivers.cmake)
if(MCAL_BOARD_TEST)
  target_sources(${PROJECT_NAME} PRIVATE tests/mcal/requirements.c tests/mcal/stack.S)
endif()

if(FIRMWARE_IMAGE STREQUAL "Hboot1")
  target_sources(${PROJECT_NAME} PRIVATE Hboot1/BootImage.c Hboot1/BootMemory.c Hboot1/BootJump.S)
elseif(FIRMWARE_IMAGE STREQUAL "AppA")
  target_sources(${PROJECT_NAME} PRIVATE App/XipCache.c)
  option(XIP_GUARD_TEST "Test XIP protections on the board" OFF)
  if(XIP_GUARD_TEST)
    target_compile_definitions(${PROJECT_NAME} PRIVATE XIP_GUARD_TEST=1)
    target_sources(${PROJECT_NAME} PRIVATE tests/boot/xip-guard.c)
  endif()
  set(APP_VERSION "1" CACHE STRING "Unsigned 32-bit App image version")
  set(APP_SLOT_BIN "${CMAKE_CURRENT_BINARY_DIR}/AppA.slot.bin")
  add_custom_command(OUTPUT "${APP_SLOT_BIN}"
    COMMAND "${NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/pack-image.cjs"
            "$<TARGET_FILE:${PROJECT_NAME}>" "${APP_SLOT_BIN}" "${APP_VERSION}"
    DEPENDS ${PROJECT_NAME} tools/pack-image.cjs Board/MemoryLayout.json Board/ImageFormat.json
    VERBATIM)
  add_custom_target(AppAImage ALL DEPENDS "${APP_SLOT_BIN}")
endif()

include(cmake/install.cmake)
