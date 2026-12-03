# Builds mupen64plus-core as a static library for Wii U (big-endian PowerPC, interpreter only, no dlopen).
set(M64P_ROOT ${CMAKE_CURRENT_LIST_DIR}/../../3rdParty/mupen64plus-core)
set(M64P_SRC ${M64P_ROOT}/src)
set(M64P_SUB ${M64P_ROOT}/subprojects)

set(M64P_SOURCES
    api/callbacks.c api/common.c api/config.c api/debugger.c api/frontend.c api/vidext.c
    backends/api/video_capture_backend.c
    backends/plugins_compat/audio_plugin_compat.c backends/plugins_compat/input_plugin_compat.c
    backends/clock_ctime_plus_delta.c backends/dummy_video_capture.c backends/file_storage.c
    device/cart/cart.c device/cart/af_rtc.c device/cart/cart_rom.c device/cart/eeprom.c
    device/cart/flashram.c device/cart/is_viewer.c device/cart/sram.c
    device/controllers/game_controller.c device/controllers/vru_controller.c
    device/controllers/paks/biopak.c device/controllers/paks/mempak.c
    device/controllers/paks/rumblepak.c device/controllers/paks/transferpak.c
    device/dd/dd_controller.c device/dd/disk.c device/device.c
    device/gb/gb_cart.c device/gb/mbc3_rtc.c device/gb/m64282fp.c
    device/memory/memory.c
    device/pif/bootrom_hle.c device/pif/cic.c device/pif/n64_cic_nus_6105.c device/pif/pif.c
    device/r4300/cached_interp.c device/r4300/cp0.c device/r4300/cp1.c device/r4300/cp2.c
    device/r4300/idec.c device/r4300/interrupt.c device/r4300/pure_interp.c
    device/r4300/r4300_core.c device/r4300/tlb.c
    device/rcp/ai/ai_controller.c device/rcp/mi/mi_controller.c device/rcp/pi/pi_controller.c
    device/rcp/rdp/fb.c device/rcp/rdp/rdp_core.c device/rcp/ri/ri_controller.c
    device/rcp/rsp/rsp_core.c device/rcp/si/si_controller.c device/rcp/vi/vi_controller.c
    device/rdram/rdram.c
    main/main.c main/util.c main/cheat.c main/eventloop.c main/rom.c main/savestates.c
    main/screenshot.c main/sdl_key_converter.c main/workqueue.c
    plugin/plugin.c plugin/dummy_video.c plugin/dummy_audio.c plugin/dummy_input.c plugin/dummy_rsp.c
    osal/files_unix.c
)
list(TRANSFORM M64P_SOURCES PREPEND ${M64P_SRC}/)
list(APPEND M64P_SOURCES
    ${M64P_SUB}/md5/md5.c
    ${M64P_SUB}/minizip/ioapi.c ${M64P_SUB}/minizip/zip.c ${M64P_SUB}/minizip/unzip.c
    ${CMAKE_CURRENT_LIST_DIR}/../osal/dynamiclib_static.c
    ${CMAKE_CURRENT_LIST_DIR}/../osal/compat.c
)

add_library(m64p_core STATIC ${M64P_SOURCES})
target_include_directories(m64p_core PUBLIC ${M64P_SRC} ${M64P_SRC}/api)
target_include_directories(m64p_core PRIVATE ${M64P_SRC}/asm_defines ${M64P_SUB} ${M64P_SUB}/md5 ${M64P_SUB}/xxhash
    $ENV{DEVKITPRO}/portlibs/wiiu/include/SDL2 $ENV{DEVKITPRO}/portlibs/ppc/include)
# M64P_BIG_ENDIAN: host is big-endian PowerPC. NO_ASM: no dynarec exists for PPC, interpreter only.
target_compile_definitions(m64p_core PRIVATE M64P_BIG_ENDIAN M64P_PARALLEL NO_ASM NDEBUG NOCRYPT NOUNCRYPT IOAPI_NO_64)
target_compile_definitions(m64p_core PUBLIC M64P_CORE_PROTOTYPES)
target_compile_options(m64p_core PRIVATE -O2 -fno-strict-aliasing -w)
target_link_libraries(m64p_core PUBLIC z png SDL2 m)
