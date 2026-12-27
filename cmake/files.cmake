# Add sources to executable/library
target_sources(${PROJECT_NAME} PRIVATE
    "Src/FaultEntry.S"
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/syscall.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/sysmem.c"
    "${APP_MAIN_SOURCE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/startup_stm32h7sxx.S"
)

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/stm32h7sxx8_flash.ld" "${CMAKE_CURRENT_BINARY_DIR}" COPYONLY)

set_target_properties(${PROJECT_NAME} PROPERTIES LINK_DEPENDS
    "${CMAKE_CURRENT_BINARY_DIR}/image.ld;${CMAKE_CURRENT_BINARY_DIR}/stm32h7sxx8_flash.ld")
