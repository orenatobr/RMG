# Video and RSP plugins for Wii U (static, see StaticPlugin.cmake). Included from Source/WiiU/CMakeLists.txt.

# RMG Wii U GL diagnostics (see GLideN64 src/wiiu_probe.h). Off unless configured with -DRMG_WIIU_PROBES=ON.
option(RMG_WIIU_PROBES "Enable the Wii U GL probes (diagnostic)" OFF)
set(WIIU_VIDEO_DIR ${CMAKE_CURRENT_LIST_DIR}/../video)
set(WIIU_3RD ${CMAKE_CURRENT_LIST_DIR}/../../3rdParty)

# ---- gx2gl patch: the interface parser must accept the IN/OUT macros GLideN64 uses (see the patch header). ----
# Applied idempotently at configure time; the submodule is never edited by hand.
set(GX2GL_SRC_ROOT ${WIIU_3RD}/gx2gl)
set(GX2GL_PATCH_FILE ${CMAKE_CURRENT_LIST_DIR}/../patches/gx2gl-interface-macros.patch)
file(READ ${GX2GL_SRC_ROOT}/src/core/gx2gl_shader_compat.cpp GX2GL_COMPAT_TEXT)
string(FIND "${GX2GL_COMPAT_TEXT}" "RMG Wii U: GLideN64 writes its interface" GX2GL_PATCH_MARK)
if(GX2GL_PATCH_MARK EQUAL -1)
    execute_process(COMMAND patch -p1 --forward --batch -i ${GX2GL_PATCH_FILE}
        WORKING_DIRECTORY ${GX2GL_SRC_ROOT}
        RESULT_VARIABLE GX2GL_PATCH_RC OUTPUT_VARIABLE GX2GL_PATCH_OUT ERROR_VARIABLE GX2GL_PATCH_ERR)
    if(NOT GX2GL_PATCH_RC EQUAL 0)
        message(FATAL_ERROR "gx2gl patch ${GX2GL_PATCH_FILE} failed: ${GX2GL_PATCH_OUT} ${GX2GL_PATCH_ERR}")
    endif()
endif()

# Second gx2gl patch (parameter lists and their qualifiers), applied on top of the first.
set(GX2GL_PATCH_FILE2 ${CMAKE_CURRENT_LIST_DIR}/../patches/gx2gl-in-qualifiers.patch)
string(FIND "${GX2GL_COMPAT_TEXT}" "RMG Wii U: GLideN64 writes parameter lists" GX2GL_PATCH_MARK2)
if(GX2GL_PATCH_MARK2 EQUAL -1)
    execute_process(COMMAND patch -p1 --forward --batch -i ${GX2GL_PATCH_FILE2}
        WORKING_DIRECTORY ${GX2GL_SRC_ROOT}
        RESULT_VARIABLE GX2GL_PATCH_RC2 OUTPUT_VARIABLE GX2GL_PATCH_OUT2 ERROR_VARIABLE GX2GL_PATCH_ERR2)
    if(NOT GX2GL_PATCH_RC2 EQUAL 0)
        message(FATAL_ERROR "gx2gl patch ${GX2GL_PATCH_FILE2} failed: ${GX2GL_PATCH_OUT2} ${GX2GL_PATCH_ERR2}")
    endif()
endif()

# Third gx2gl patch (fetch shader and buffer lifetime: wait for the GPU before freeing or rewriting storage it reads).
set(GX2GL_PATCH_FILE3 ${CMAKE_CURRENT_LIST_DIR}/../patches/gx2gl-fetch-buffer-lifetime.patch)
file(READ ${GX2GL_SRC_ROOT}/src/core/gl_shader.cpp GX2GL_SHADER_TEXT)
string(FIND "${GX2GL_SHADER_TEXT}" "RMG Wii U: the fetch shader depends only on the streams" GX2GL_PATCH_MARK3)
if(GX2GL_PATCH_MARK3 EQUAL -1)
    execute_process(COMMAND patch -p1 --forward --batch -i ${GX2GL_PATCH_FILE3}
        WORKING_DIRECTORY ${GX2GL_SRC_ROOT}
        RESULT_VARIABLE GX2GL_PATCH_RC3 OUTPUT_VARIABLE GX2GL_PATCH_OUT3 ERROR_VARIABLE GX2GL_PATCH_ERR3)
    if(NOT GX2GL_PATCH_RC3 EQUAL 0)
        message(FATAL_ERROR "gx2gl patch ${GX2GL_PATCH_FILE3} failed: ${GX2GL_PATCH_OUT3} ${GX2GL_PATCH_ERR3}")
    endif()
endif()

# Fourth gx2gl patch (CPU clear of RGBA8 surfaces writes the bytes in memory order: R, G, B, A).
set(GX2GL_PATCH_FILE4 ${CMAKE_CURRENT_LIST_DIR}/../patches/gx2gl-clear-rgba8-byte-order.patch)
file(READ ${GX2GL_SRC_ROOT}/src/state/gl_state.cpp GX2GL_STATE_TEXT)
string(FIND "${GX2GL_STATE_TEXT}" "RMG Wii U: the surface stores R, G, B, A" GX2GL_PATCH_MARK4)
if(GX2GL_PATCH_MARK4 EQUAL -1)
    execute_process(COMMAND patch -p1 --forward --batch -i ${GX2GL_PATCH_FILE4}
        WORKING_DIRECTORY ${GX2GL_SRC_ROOT}
        RESULT_VARIABLE GX2GL_PATCH_RC4 OUTPUT_VARIABLE GX2GL_PATCH_OUT4 ERROR_VARIABLE GX2GL_PATCH_ERR4)
    if(NOT GX2GL_PATCH_RC4 EQUAL 0)
        message(FATAL_ERROR "gx2gl patch ${GX2GL_PATCH_FILE4} failed: ${GX2GL_PATCH_OUT4} ${GX2GL_PATCH_ERR4}")
    endif()
endif()

# Fifth gx2gl patch (flush the zeroed surface storage; GX2 scissor = viewport and scissor and target).
set(GX2GL_PATCH_FILE5 ${CMAKE_CURRENT_LIST_DIR}/../patches/gx2gl-scissor-and-surface-flush.patch)
file(READ ${GX2GL_SRC_ROOT}/src/core/gl_framebuffer.cpp GX2GL_FRAMEBUFFER_TEXT)
string(FIND "${GX2GL_FRAMEBUFFER_TEXT}" "RMG Wii U: the zeroing above is a CPU write" GX2GL_PATCH_MARK5)
if(GX2GL_PATCH_MARK5 EQUAL -1)
    execute_process(COMMAND patch -p1 --forward --batch -i ${GX2GL_PATCH_FILE5}
        WORKING_DIRECTORY ${GX2GL_SRC_ROOT}
        RESULT_VARIABLE GX2GL_PATCH_RC5 OUTPUT_VARIABLE GX2GL_PATCH_OUT5 ERROR_VARIABLE GX2GL_PATCH_ERR5)
    if(NOT GX2GL_PATCH_RC5 EQUAL 0)
        message(FATAL_ERROR "gx2gl patch ${GX2GL_PATCH_FILE5} failed: ${GX2GL_PATCH_OUT5} ${GX2GL_PATCH_ERR5}")
    endif()
endif()

# Sixth gx2gl patch (flush the zeroed texture storage: CPU writes must reach the GPU).
set(GX2GL_PATCH_FILE6 ${CMAKE_CURRENT_LIST_DIR}/../patches/gx2gl-texture-zero-flush.patch)
file(READ ${GX2GL_SRC_ROOT}/src/core/gl_texture.cpp GX2GL_TEXTURE_TEXT)
string(FIND "${GX2GL_TEXTURE_TEXT}" "RMG Wii U: the zeroing is a CPU write" GX2GL_PATCH_MARK6)
if(GX2GL_PATCH_MARK6 EQUAL -1)
    execute_process(COMMAND patch -p1 --forward --batch -i ${GX2GL_PATCH_FILE6}
        WORKING_DIRECTORY ${GX2GL_SRC_ROOT}
        RESULT_VARIABLE GX2GL_PATCH_RC6 OUTPUT_VARIABLE GX2GL_PATCH_OUT6 ERROR_VARIABLE GX2GL_PATCH_ERR6)
    if(NOT GX2GL_PATCH_RC6 EQUAL 0)
        message(FATAL_ERROR "gx2gl patch ${GX2GL_PATCH_FILE6} failed: ${GX2GL_PATCH_OUT6} ${GX2GL_PATCH_ERR6}")
    endif()
endif()

# Seventh gx2gl patch (loose uniform block: word offsets, array stride, per draw copies).
set(GX2GL_PATCH_FILE7 ${CMAKE_CURRENT_LIST_DIR}/../patches/gx2gl-loose-uniform-block.patch)
file(READ ${GX2GL_SRC_ROOT}/src/core/gl_shader.cpp GX2GL_SHADER_TEXT7)
string(FIND "${GX2GL_SHADER_TEXT7}" "RMG Wii U: GX2 reports the offset of a uniform block member" GX2GL_PATCH_MARK7)
if(GX2GL_PATCH_MARK7 EQUAL -1)
    execute_process(COMMAND patch -p1 --forward --batch -i ${GX2GL_PATCH_FILE7}
        WORKING_DIRECTORY ${GX2GL_SRC_ROOT}
        RESULT_VARIABLE GX2GL_PATCH_RC7 OUTPUT_VARIABLE GX2GL_PATCH_OUT7 ERROR_VARIABLE GX2GL_PATCH_ERR7)
    if(NOT GX2GL_PATCH_RC7 EQUAL 0)
        message(FATAL_ERROR "gx2gl patch ${GX2GL_PATCH_FILE7} failed: ${GX2GL_PATCH_OUT7} ${GX2GL_PATCH_ERR7}")
    endif()
endif()

# Eighth gx2gl patch (texture render targets keep OpenGL's orientation), applied on top of the seventh.
set(GX2GL_PATCH_FILE8 ${CMAKE_CURRENT_LIST_DIR}/../patches/gx2gl-render-target-orientation.patch)
file(READ ${GX2GL_SRC_ROOT}/src/state/gl_state.cpp GX2GL_STATE_TEXT8)
string(FIND "${GX2GL_STATE_TEXT8}" "RMG Wii U: render target orientation" GX2GL_PATCH_MARK8)
if(GX2GL_PATCH_MARK8 EQUAL -1)
    execute_process(COMMAND patch -p1 --forward --batch -i ${GX2GL_PATCH_FILE8}
        WORKING_DIRECTORY ${GX2GL_SRC_ROOT}
        RESULT_VARIABLE GX2GL_PATCH_RC8 OUTPUT_VARIABLE GX2GL_PATCH_OUT8 ERROR_VARIABLE GX2GL_PATCH_ERR8)
    if(NOT GX2GL_PATCH_RC8 EQUAL 0)
        message(FATAL_ERROR "gx2gl patch ${GX2GL_PATCH_FILE8} failed: ${GX2GL_PATCH_OUT8} ${GX2GL_PATCH_ERR8}")
    endif()
endif()

# Ninth gx2gl patch (mip level 1 was written outside the mip buffer), applied on top of the eighth.
set(GX2GL_PATCH_FILE9 ${CMAKE_CURRENT_LIST_DIR}/../patches/gx2gl-mip-level-one.patch)
file(READ ${GX2GL_SRC_ROOT}/src/core/gl_texture.cpp GX2GL_TEXTURE_TEXT9)
string(FIND "${GX2GL_TEXTURE_TEXT9}" "RMG Wii U: mipLevelOffset[0] is the distance of level 1" GX2GL_PATCH_MARK9)
if(GX2GL_PATCH_MARK9 EQUAL -1)
    execute_process(COMMAND patch -p1 --forward --batch -i ${GX2GL_PATCH_FILE9}
        WORKING_DIRECTORY ${GX2GL_SRC_ROOT}
        RESULT_VARIABLE GX2GL_PATCH_RC9 OUTPUT_VARIABLE GX2GL_PATCH_OUT9 ERROR_VARIABLE GX2GL_PATCH_ERR9)
    if(NOT GX2GL_PATCH_RC9 EQUAL 0)
        message(FATAL_ERROR "gx2gl patch ${GX2GL_PATCH_FILE9} failed: ${GX2GL_PATCH_OUT9} ${GX2GL_PATCH_ERR9}")
    endif()
endif()

# Tenth gx2gl patch (color blits from a texture attachment were skipped), applied on top of the ninth.
set(GX2GL_PATCH_FILE10 ${CMAKE_CURRENT_LIST_DIR}/../patches/gx2gl-color-blit-read-surface.patch)
file(READ ${GX2GL_SRC_ROOT}/src/core/gl_framebuffer.cpp GX2GL_FRAMEBUFFER_TEXT10)
string(FIND "${GX2GL_FRAMEBUFFER_TEXT10}" "RMG Wii U: publish the format only with a usable view" GX2GL_PATCH_MARK10)
if(GX2GL_PATCH_MARK10 EQUAL -1)
    execute_process(COMMAND patch -p1 --forward --batch -i ${GX2GL_PATCH_FILE10}
        WORKING_DIRECTORY ${GX2GL_SRC_ROOT}
        RESULT_VARIABLE GX2GL_PATCH_RC10 OUTPUT_VARIABLE GX2GL_PATCH_OUT10 ERROR_VARIABLE GX2GL_PATCH_ERR10)
    if(NOT GX2GL_PATCH_RC10 EQUAL 0)
        message(FATAL_ERROR "gx2gl patch ${GX2GL_PATCH_FILE10} failed: ${GX2GL_PATCH_OUT10} ${GX2GL_PATCH_ERR10}")
    endif()
endif()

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
if(RMG_WIIU_PROBES)
    target_compile_definitions(wiiu_video_plugins PRIVATE RMG_WIIU_PROBES)
endif()
target_link_libraries(wiiu_video_plugins PUBLIC wiiu_rsp_hle wiiu_gliden64 m64p_core gx2gl33 rmgcore_core_symbols)

# ---- Harness: boots a ROM with RSP HLE and a video plugin (rmg_video_boot) ----
add_executable(rmg_video_boot tests/video_boot.c)
target_include_directories(rmg_video_boot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(rmg_video_boot PRIVATE wiiu_video_plugins m64p_core wut)
wut_create_rpx(rmg_video_boot)
