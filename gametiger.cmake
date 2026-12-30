# The engine of GameTiger for CMake: the display, keys, sound, battery, flash, microSD card,
# fonts, menus and the list of games from the card. Include this file before the Pico SDK:
#
#   include(sdk/gametiger.cmake)                        # Sets the board
#   include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)
#   project(...)
#   pico_sdk_init()
#   add_executable(program ...)
#   gametiger_app(program)                              # A program for the slot, a .tiger file
#
# The firmware calls gametiger_engine instead, as it is not in the slot.

set(GAMETIGER_SDK ${CMAKE_CURRENT_LIST_DIR})

# The board must be set before the Pico SDK is imported, otherwise it falls back to "pico"
set(PICO_BOARD gametiger_rp2040)
list(APPEND PICO_BOARD_HEADER_DIRS ${GAMETIGER_SDK}/boards)

# The parts of the flash, from its end: settings and scores, saves of games if the card fails,
# and the slot for a program or game from the card. The firmware is in front of them.
set(GAMETIGER_FLASH_SIZE 8388608)
set(GAMETIGER_SAVE_AREA_SIZE 65536)
set(GAMETIGER_GAME_SAVE_AREA_SIZE 1114112)
set(GAMETIGER_ROM_AREA_SIZE 5111808)
# The 2 MB in front of them are the firmware's. It sets PICO_FLASH_SIZE_BYTES to this.
math(EXPR GAMETIGER_FIRMWARE_FLASH_SIZE "${GAMETIGER_FLASH_SIZE} - ${GAMETIGER_SAVE_AREA_SIZE} - ${GAMETIGER_GAME_SAVE_AREA_SIZE} - ${GAMETIGER_ROM_AREA_SIZE}")

# Adds the engine to a target
function(gametiger_engine TARGET)
    set(SOURCES
        ${GAMETIGER_SDK}/src/drivers/audio.cpp
        ${GAMETIGER_SDK}/src/drivers/battery.cpp
        ${GAMETIGER_SDK}/src/drivers/checksum.cpp
        ${GAMETIGER_SDK}/src/drivers/display.cpp
        ${GAMETIGER_SDK}/src/drivers/keyboard.cpp
        ${GAMETIGER_SDK}/src/drivers/program.cpp
        ${GAMETIGER_SDK}/src/drivers/saveflash.cpp
        ${GAMETIGER_SDK}/src/drivers/sdbus.cpp
        ${GAMETIGER_SDK}/src/drivers/sdcard.cpp
        ${GAMETIGER_SDK}/src/engine/assets.cpp
        ${GAMETIGER_SDK}/src/engine/batteryicon.cpp
        ${GAMETIGER_SDK}/src/engine/batterysave.cpp
        ${GAMETIGER_SDK}/src/engine/cardsave.cpp
        ${GAMETIGER_SDK}/src/engine/common.cpp
        ${GAMETIGER_SDK}/src/engine/font.cpp
        ${GAMETIGER_SDK}/src/engine/framebuffer.cpp
        ${GAMETIGER_SDK}/src/engine/gamesave.cpp
        ${GAMETIGER_SDK}/src/engine/image.cpp
        ${GAMETIGER_SDK}/src/engine/romstore.cpp
        ${GAMETIGER_SDK}/src/engine/savedata.cpp
        ${GAMETIGER_SDK}/src/engine/sound.cpp
        ${GAMETIGER_SDK}/src/engine/storage.cpp
        ${GAMETIGER_SDK}/src/engine/text.cpp
        ${GAMETIGER_SDK}/src/engine/theme.cpp
    )
    target_sources(${TARGET} PRIVATE ${SOURCES} ${GAMETIGER_SDK}/third_party/fatfs/ff.c ${GAMETIGER_SDK}/third_party/fatfs/ffunicode.c)
    set_source_files_properties(${SOURCES} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wno-unused-parameter")
    pico_generate_pio_header(${TARGET} ${GAMETIGER_SDK}/src/drivers/sdbus.pio)
    pico_generate_pio_header(${TARGET} ${GAMETIGER_SDK}/src/drivers/displaypicture.pio)
    target_include_directories(${TARGET} PRIVATE ${GAMETIGER_SDK}/src ${GAMETIGER_SDK}/assets ${GAMETIGER_SDK}/third_party)
    target_compile_definitions(${TARGET} PRIVATE
        RP2040=1
        SAVE_AREA_SIZE=${GAMETIGER_SAVE_AREA_SIZE}
        GAME_SAVE_AREA_SIZE=${GAMETIGER_GAME_SAVE_AREA_SIZE}
        ROM_AREA_SIZE=${GAMETIGER_ROM_AREA_SIZE}
        LINKER_FLASH_SIZE=${GAMETIGER_FIRMWARE_FLASH_SIZE}
        PICO_CLOCK_ADJUST_PERI_CLOCK_WITH_SYS_CLOCK=1
    )
    target_link_libraries(${TARGET}
        pico_stdlib
        pico_rand
        hardware_spi
        hardware_pwm
        hardware_adc
        hardware_dma
        hardware_flash
        hardware_pio
        pico_flash
        hardware_sync
        hardware_watchdog
        hardware_vreg
    )
    # std::vector calls it, see engine/common.cpp
    target_link_options(${TARGET} PRIVATE LINKER:--wrap=_ZSt20__throw_length_errorPKc)
endfunction()

# Adds the engine, the main loop (src/engine/appmain.cpp) and the list of games
# (src/screens/romlistscreen.cpp) to a program in the slot, which the firmware starts from
# the card. The program defines screenRegistry and listSprite. sdk/tools/pack.py makes the
# .tiger file from the .bin file.
function(gametiger_app TARGET)
    gametiger_engine(${TARGET})
    set(SOURCES ${GAMETIGER_SDK}/src/engine/appmain.cpp ${GAMETIGER_SDK}/src/screens/romlistscreen.cpp)
    target_sources(${TARGET} PRIVATE ${SOURCES})
    set_source_files_properties(${SOURCES} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wno-unused-parameter")
    target_compile_definitions(${TARGET} PRIVATE GAMETIGER_APP=1)
    pico_add_linker_script_override_path(${TARGET} ${GAMETIGER_SDK}/linker GLOB_FILES)
    pico_enable_stdio_usb(${TARGET} 0)
    pico_enable_stdio_uart(${TARGET} 0)
    pico_add_extra_outputs(${TARGET})
endfunction()
