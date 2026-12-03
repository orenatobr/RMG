# The final application: menu UI + RMG-Core + static plugins in one executable.
include(${CMAKE_CURRENT_LIST_DIR}/Packaging.cmake)

set(RMG_APP_SOURCES
    app/main.cpp
    app/emulator_host.cpp
    app/core_settings_store.cpp
    app/sd_rom_source.cpp
    app/ui_input.cpp
    app/script_driver.cpp
    app/watchdog.cpp)

add_executable(rmg_wiiu_app ${RMG_APP_SOURCES})
# The settings bridge reads and writes arbitrary section/key pairs, which RMG-Core only declares under
# CORE_INTERNAL. RMG-Core is a static library of this project, so there is no ABI boundary to respect, and the
# define is limited to this one file.
set_source_files_properties(app/core_settings_store.cpp PROPERTIES COMPILE_DEFINITIONS CORE_INTERNAL)
target_include_directories(rmg_wiiu_app PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/..                # "app/..." and "ui/..."
    ${CMAKE_CURRENT_LIST_DIR}/../..             # "WiiU/..." (rmgcore, video, audio, input)
    ${CMAKE_CURRENT_LIST_DIR}/../../RMG-Core    # "Core.hpp", "Settings.hpp", ...
    ${CMAKE_CURRENT_LIST_DIR}/../ui/include)

# The UI is a reusable library target when the UI cmake provides one, otherwise its source list.
if(TARGET rmg_ui)
    target_link_libraries(rmg_wiiu_app PRIVATE rmg_ui)
else()
    target_sources(rmg_wiiu_app PRIVATE ${RMG_UI_LIB_SOURCES})
endif()

target_link_libraries(rmg_wiiu_app PRIVATE
    wiiu_video_plugins rmg_core rmgcore_core_symbols wiiu_audio_plugin wiiu_input_plugin m64p_core gx2gl33 wut)
# m64p_core publishes M64P_CORE_PROTOTYPES for C users, the app only uses the C++ RMG-Core API.
target_compile_options(rmg_wiiu_app PRIVATE -UM64P_CORE_PROTOTYPES)
# The core's ROM database (save type and other per game settings), written to the SD card at startup.
# GLideN64.custom.ini is left out on purpose: its settings are for framebuffer emulation, which is off, and the Jet
# Force Gemini section (fbInfoDisabled=0) leaves that game with a black screen.
dkp_add_embedded_binary_library(rmg_rom_database ${CMAKE_CURRENT_LIST_DIR}/../../3rdParty/mupen64plus-core/data/mupen64plus.ini)
target_link_libraries(rmg_wiiu_app PRIVATE rmg_rom_database)
wut_create_rpx(rmg_wiiu_app)

rmg_wiiu_package(rmg_wiiu_app)
