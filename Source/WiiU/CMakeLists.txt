cmake_minimum_required(VERSION 3.13)
project(rmg_wiiu C CXX)
include("$ENV{DEVKITPRO}/cmake/WiiU.cmake")

# Cemu hangs on conditional trap instructions (libstdc++ puts one in every shared_ptr copy, also in prebuilt
# libraries), so they are replaced by nop in the linked ELF. wut_create_rpx() converts the ELF to an RPX in a
# POST_BUILD step of the target, and POST_BUILD steps run in the order they were added, so the patch has to be
# registered first: wrap wut_create_rpx() (the original stays callable as _wut_create_rpx).
# Resolved here, not inside the function: CMAKE_CURRENT_LIST_DIR there is the directory of the caller.
get_filename_component(RMG_PATCH_TRAPS ${CMAKE_CURRENT_LIST_DIR}/../../Script/WiiU/patch_trap_instructions.py ABSOLUTE)
function(wut_create_rpx TARGET)
    add_custom_command(TARGET ${TARGET} POST_BUILD
        COMMAND python3 ${RMG_PATCH_TRAPS} $<TARGET_FILE:${TARGET}>
        VERBATIM)
    _wut_create_rpx(${TARGET} ${ARGN})
endfunction()
include(cmake/MupenCore.cmake)
include(cmake/StaticPlugin.cmake)

# GL 3.3 core over GX2 with the CafeGLSL runtime shader compiler (see Script/WiiU/fetch-cafeglsl.sh).
set(GX2GL_CAFEGLSL_ROOT "" CACHE PATH "CafeGLSL root")
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../3rdParty/gx2gl gx2gl)

# Milestone 1: boot a ROM with the core's dummy plugins and log VI frames.
add_executable(rmg_core_boot tests/core_boot.c)
target_link_libraries(rmg_core_boot PRIVATE m64p_core wut)
wut_create_rpx(rmg_core_boot)

# Self test for wiiu_static_plugin(): two plugins with clashing global names must link together.
add_library(plugin_a_raw STATIC tests/static_plugin/plugin_a.c tests/static_plugin/helper_a.c)
add_library(plugin_b_raw STATIC tests/static_plugin/plugin_b.c tests/static_plugin/helper_b.c)
target_compile_options(plugin_a_raw PRIVATE -fvisibility=hidden)
target_compile_options(plugin_b_raw PRIVATE -fvisibility=hidden)
wiiu_static_plugin(plugin_a PREFIX plugin_a LIBRARY plugin_a_raw)
wiiu_static_plugin(plugin_b PREFIX plugin_b LIBRARY plugin_b_raw)
add_executable(rmg_static_plugin_test tests/static_plugin/main.c)
target_link_libraries(rmg_static_plugin_test PRIVATE plugin_a plugin_b wut)
wut_create_rpx(rmg_static_plugin_test)

# --- UI (owner: UI) ---
include(cmake/Ui.cmake)
# --- end UI ---

# >>> rmg video (owner: video engineer): RSP HLE + GLideN64 static plugins and harness
include(cmake/Video.cmake)
# <<< rmg video

# ---- BEGIN RMG-Core static port (rmgcore) ----
include(cmake/RmgCore.cmake)
# Audio plugin (RMG-Audio.so): N64 DAC rate resampling to 48 kHz on an SDL2 queue (wiiu-sdl2, AX backend).
add_library(wiiu_audio_plugin STATIC audio/wiiu_audio.cpp)
target_include_directories(wiiu_audio_plugin PRIVATE ${RMG_CORE_DIR} ${WIIU_SOURCE_DIR} $ENV{DEVKITPRO}/portlibs/wiiu/include/SDL2)
target_link_libraries(wiiu_audio_plugin PUBLIC wut SDL2)

# Audio self test: drives the audio table with a fake AUDIO_INFO and RDRAM.
add_executable(rmg_audio_plugin_test tests/audio_plugin_test.cpp)
target_include_directories(rmg_audio_plugin_test PRIVATE ${RMG_CORE_DIR} ${WIIU_SOURCE_DIR})
target_link_libraries(rmg_audio_plugin_test PRIVATE wiiu_audio_plugin rmg_core m64p_core wut)
wut_create_rpx(rmg_audio_plugin_test)

# Input plugin (RMG-Input.so): GamePad and Wii controllers, rumble pak, scripted input.
add_library(wiiu_input_plugin STATIC input/wiiu_input.cpp)
target_include_directories(wiiu_input_plugin PRIVATE ${RMG_CORE_DIR} ${WIIU_SOURCE_DIR})
target_link_libraries(wiiu_input_plugin PUBLIC wut)

# Input self test: drives the RMG-Input table GetKeys() from a scripted sequence, without the core.
add_executable(rmg_input_script_test tests/input_script_test.cpp)
target_include_directories(rmg_input_script_test PRIVATE ${RMG_CORE_DIR})
target_link_libraries(rmg_input_script_test PRIVATE wiiu_input_plugin rmg_core m64p_core wut)
wut_create_rpx(rmg_input_script_test)

# Milestone A: RMG-Core boots a ROM through its real API with libraries from the static registry.
add_executable(rmg_rmgcore_boot tests/rmgcore_boot.cpp)
target_include_directories(rmg_rmgcore_boot PRIVATE ${RMG_CORE_DIR})
target_link_libraries(rmg_rmgcore_boot PRIVATE rmg_core rmgcore_core_symbols wiiu_input_plugin wiiu_audio_plugin m64p_core wut)
wut_create_rpx(rmg_rmgcore_boot)
# ---- END RMG-Core static port (rmgcore) ----

# --- final application (owner: lead) ---
include(cmake/App.cmake)
# --- end final application ---

# Isolated atomic test, see tests/atomic_selftest.cpp.
add_executable(rmg_atomic_selftest tests/atomic_selftest.cpp)
target_link_libraries(rmg_atomic_selftest PRIVATE wut)
wut_create_rpx(rmg_atomic_selftest)

# --- endian tests (owner: endian) ---
include(cmake/EndianTest.cmake)
# --- end endian tests ---

# --- test log mirror (owner: lead) ---
# Every executable is linked with --wrap=OSReport so its log is also written to the SD card when the test
# directory exists (see osal/log_wrap.c). Deferred so that it also covers targets added by the blocks above.
function(rmg_wiiu_apply_log_wrap)
    get_property(RMG_ALL_TARGETS DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY BUILDSYSTEM_TARGETS)
    foreach(RMG_TARGET IN LISTS RMG_ALL_TARGETS)
        get_target_property(RMG_TARGET_TYPE ${RMG_TARGET} TYPE)
        if(RMG_TARGET_TYPE STREQUAL "EXECUTABLE")
            target_sources(${RMG_TARGET} PRIVATE ${CMAKE_CURRENT_LIST_DIR}/osal/log_wrap.c)
            target_link_options(${RMG_TARGET} PRIVATE -Wl,--wrap=OSReport)
        endif()
    endforeach()
endfunction()
cmake_language(DEFER DIRECTORY ${CMAKE_SOURCE_DIR} CALL rmg_wiiu_apply_log_wrap)
# --- end test log mirror ---
