# wiiu_static_plugin(<target> PREFIX <prefix> LIBRARY <static_lib_target>)
#
# The Wii U has no dlopen, so plugins are linked statically, but every mupen64plus plugin exports the same
# symbol names (PluginStartup, InitiateGFX, ...). This turns <static_lib_target> into the object library
# <target> whose only global symbols are the plugin API names prefixed with <prefix>_ (for example
# gliden64_PluginStartup). Plugin sources must be compiled with -fvisibility=hidden and mark their API
# functions with default visibility (the mupen64plus EXPORT macro does this).
set(WIIU_PLUGIN_API_SYMBOLS
    PluginStartup PluginShutdown PluginGetVersion
    # video
    ChangeWindow InitiateGFX MoveScreen ProcessDList ProcessRDPList RomClosed RomOpen ShowCFB UpdateScreen
    ViStatusChanged ViWidthChanged ReadScreen2 SetRenderingCallback ResizeVideoOutput FBRead FBWrite
    FBGetFrameBufferInfo
    # audio
    AiDacrateChanged AiLenChanged InitiateAudio ProcessAList SetSpeedFactor VolumeUp VolumeDown
    VolumeGetLevel VolumeSetLevel VolumeMute VolumeGetString
    # input
    ControllerCommand GetKeys InitiateControllers ReadController SDL_KeyDown SDL_KeyUp RenderCallback SendVRUWord
    # rsp
    DoRspCycles InitiateRSP
)

function(wiiu_static_plugin TARGET)
    cmake_parse_arguments(P "" "PREFIX;LIBRARY" "" ${ARGN})
    if(NOT P_PREFIX OR NOT P_LIBRARY)
        message(FATAL_ERROR "wiiu_static_plugin needs PREFIX and LIBRARY")
    endif()
    set(OUT_DIR ${CMAKE_CURRENT_BINARY_DIR}/static_plugin/${TARGET})
    set(MERGED ${OUT_DIR}/${TARGET}_merged.o)
    set(RENAMED ${OUT_DIR}/${TARGET}.o)
    set(SYMMAP ${OUT_DIR}/symbols.map)
    set(SYMMAP_TEXT "")
    foreach(sym IN LISTS WIIU_PLUGIN_API_SYMBOLS)
        string(APPEND SYMMAP_TEXT "${sym} ${P_PREFIX}_${sym}\n")
    endforeach()
    file(MAKE_DIRECTORY ${OUT_DIR})
    file(WRITE ${SYMMAP} "${SYMMAP_TEXT}")
    set(LD $ENV{DEVKITPPC}/bin/powerpc-eabi-ld)
    set(OBJCOPY $ENV{DEVKITPPC}/bin/powerpc-eabi-objcopy)
    add_custom_command(
        OUTPUT ${RENAMED}
        COMMAND ${LD} -r --whole-archive $<TARGET_FILE:${P_LIBRARY}> --no-whole-archive -o ${MERGED}
        COMMAND ${OBJCOPY} --localize-hidden --redefine-syms=${SYMMAP} ${MERGED} ${RENAMED}
        DEPENDS ${P_LIBRARY}
        COMMENT "Prefixing plugin API symbols of ${P_LIBRARY} with ${P_PREFIX}_"
        VERBATIM)
    add_library(${TARGET} OBJECT IMPORTED GLOBAL)
    set_target_properties(${TARGET} PROPERTIES IMPORTED_OBJECTS ${RENAMED})
    add_custom_target(${TARGET}_build DEPENDS ${RENAMED})
    add_dependencies(${TARGET} ${TARGET}_build)
    target_link_libraries(${TARGET} INTERFACE ${P_LIBRARY})
endfunction()
