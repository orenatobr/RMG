# Video and RSP plugins for Wii U (static, see StaticPlugin.cmake). Included from Source/WiiU/CMakeLists.txt.
set(WIIU_VIDEO_DIR ${CMAKE_CURRENT_LIST_DIR}/../video)
set(WIIU_3RD ${CMAKE_CURRENT_LIST_DIR}/../../3rdParty)

# ---- RSP HLE (mupen64plus-rsp-hle). Big-endian host: its memory.h maps S, S8, S16 to identity. ----
set(RSP_HLE_ROOT ${WIIU_3RD}/mupen64plus-rsp-hle/src)
set(RSP_HLE_SOURCES
    alist.c alist_audio.c alist_naudio.c alist_nead.c audio.c cicx105.c hle.c hvqm.c jpeg.c
    memory.c mp3.c musyx.c re2.c plugin.c)
list(TRANSFORM RSP_HLE_SOURCES PREPEND ${RSP_HLE_ROOT}/)
add_library(rsp_hle_raw STATIC ${RSP_HLE_SOURCES} ${WIIU_VIDEO_DIR}/osal_plugin_stubs.c)
target_include_directories(rsp_hle_raw PRIVATE ${RSP_HLE_ROOT} ${WIIU_3RD}/mupen64plus-core/src/api
    ${WIIU_3RD}/mupen64plus-core/src/osal)
target_compile_definitions(rsp_hle_raw PRIVATE M64P_BIG_ENDIAN)
target_compile_options(rsp_hle_raw PRIVATE -O2 -fvisibility=hidden -w)
wiiu_static_plugin(wiiu_rsp_hle PREFIX rsphle LIBRARY rsp_hle_raw)

include(${CMAKE_CURRENT_LIST_DIR}/VideoGliden64.cmake)

# ---- Plugin tables handed to the integrator ----
add_library(wiiu_video_plugins STATIC ${WIIU_VIDEO_DIR}/core_api_table.c ${WIIU_VIDEO_DIR}/rsp_hle_table.c
    ${WIIU_VIDEO_DIR}/vidext_gx2gl.c ${WIIU_VIDEO_DIR}/gliden64_table.c)
target_include_directories(wiiu_video_plugins PUBLIC ${WIIU_VIDEO_DIR} ${CMAKE_CURRENT_LIST_DIR}/../../3rdParty/mupen64plus-core/src
    ${CMAKE_CURRENT_LIST_DIR}/../../3rdParty/mupen64plus-core/src/api)
target_compile_options(wiiu_video_plugins PRIVATE -O2 -w)
target_link_libraries(wiiu_video_plugins PUBLIC wiiu_rsp_hle wiiu_gliden64 m64p_core gx2gl33 rmgcore_core_symbols)

# ---- Harness: boots a ROM with RSP HLE and a video plugin (rmg_video_boot) ----
add_executable(rmg_video_boot tests/video_boot.c)
target_include_directories(rmg_video_boot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(rmg_video_boot PRIVATE wiiu_video_plugins m64p_core wut)
wut_create_rpx(rmg_video_boot)
