cmake_minimum_required(VERSION 3.22)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME Numpad_R3)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME})
string(PREPEND CMAKE_EXE_LINKER_FLAGS "-T\"${CMAKE_CURRENT_SOURCE_DIR}/App/retained.ld\" ")
message("Build type: " ${CMAKE_BUILD_TYPE})

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user sources here
    App/runtime.c
    App/usb/hid_transport.c
    App/usb/commands.c
    App/keyboard.c
    App/keymap.c
    App/scan_timer.c
    App/performance.c
    BSP/lcd_delta.c
    BSP/matrix.c
    App/boot.c
    BSP/rgb.c
    BSP/display.c
    BSP/touch.c
    BSP/cal_store.c
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined include paths
    App BSP Platform ../shared/generated
)

# Add project symbols (macros)
set(R3_RGB_DIAG ON CACHE BOOL "Touch light pad" FORCE)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    $<$<BOOL:${R3_RGB_DIAG}>:R3_RGB_DIAG=1>
    # Add user defined symbols
)

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
add_custom_command(TARGET ${CMAKE_PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:${CMAKE_PROJECT_NAME}> ${CMAKE_PROJECT_NAME}.hex
    COMMAND ${CMAKE_OBJCOPY} -I ihex --gap-fill 0xff -O binary ${CMAKE_PROJECT_NAME}.hex ${CMAKE_PROJECT_NAME}.bin
    VERBATIM)
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx

    # Add user defined libraries
)
# 实验目标独立构建，默认版保留原有 USB 枚举和分区。
option(R3_CAST_LAB "Enable the experimental R3 WinUSB LCD interface" OFF)
if(R3_CAST_LAB)
    target_compile_definitions(stm32cubemx INTERFACE USBD_CLASS_BOS_ENABLED=1 R3_CAST_LAB=1)
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE App/cast/stream.c App/cast/service.c App/usb/cast_usb.c)
    set_source_files_properties(App/cast/stream.c App/cast/service.c App/usb/cast_usb.c
        PROPERTIES COMPILE_OPTIONS "$<$<CONFIG:Release>:-O3>")
endif()

# R3 modules
set(R3_EFFECT_MASK 255 CACHE STRING "Enabled effect sources (nonzero 8 bits)")
set(R3_APP_MASK 15 CACHE STRING "Optional panel app sources (4 bits)")
include(cmake/panel.cmake)
target_sources(${CMAKE_PROJECT_NAME} PRIVATE ${PANEL_SOURCES})
# 只对渲染热路径优先优化速度，保留键盘扫描、触控和灯光原有的编译时序。
set_source_files_properties(BSP/lcd_delta.c App/panel/drawing.c App/panel/apps/pet.c
    PROPERTIES COMPILE_OPTIONS "$<$<CONFIG:Release>:-O3>")
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE R3_EFFECT_MASK=${R3_EFFECT_MASK} R3_APP_MASK=${R3_APP_MASK})
