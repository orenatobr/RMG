# Endian test (owner: endian). rmg_endian_test runs the same cases as Script/WiiU/endian-host-test.sh on the
# big endian Wii U and compares them with tests/endian/endian_golden.h (generated on little endian from the
# pre-endian GLideN64 code). The GLideN64 texture decoders, gDP loaders and helpers are extracted verbatim by
# Script/WiiU/endian_extract.py at build time, so the test always runs the working tree code.
get_filename_component(RMG_ENDIAN_TEST ${CMAKE_CURRENT_LIST_DIR}/../tests/endian ABSOLUTE)
get_filename_component(RMG_ENDIAN_EXTRACT ${CMAKE_CURRENT_LIST_DIR}/../../../Script/WiiU/endian_extract.py ABSOLUTE)
get_filename_component(RMG_ENDIAN_GLIDEN ${CMAKE_CURRENT_LIST_DIR}/../../3rdParty/mupen64plus-video-GLideN64/src ABSOLUTE)
set(RMG_ENDIAN_GEN ${CMAKE_CURRENT_BINARY_DIR}/endian_gen)
set(RMG_ENDIAN_GEN_FILES
    ${RMG_ENDIAN_GEN}/loaders.inc ${RMG_ENDIAN_GEN}/textures.inc ${RMG_ENDIAN_GEN}/decoders.inc
    ${RMG_ENDIAN_GEN}/converters.inc ${RMG_ENDIAN_GEN}/wrappers.inc)
add_custom_command(OUTPUT ${RMG_ENDIAN_GEN_FILES}
    COMMAND python3 ${RMG_ENDIAN_EXTRACT} cur ${RMG_ENDIAN_GLIDEN} ${RMG_ENDIAN_TEST} ${RMG_ENDIAN_GEN}
    DEPENDS ${RMG_ENDIAN_EXTRACT} ${RMG_ENDIAN_GLIDEN}/gDP.cpp ${RMG_ENDIAN_GLIDEN}/Textures.cpp
        ${RMG_ENDIAN_GLIDEN}/BufferCopy/RDRAMtoColorBuffer.cpp ${RMG_ENDIAN_TEST}/wrappers_cur.inc
    VERBATIM)
add_custom_target(rmg_endian_gen DEPENDS ${RMG_ENDIAN_GEN_FILES})

add_executable(rmg_endian_test ${RMG_ENDIAN_TEST}/endian_main.cpp ${RMG_ENDIAN_TEST}/endian_bits.cpp ${RMG_ENDIAN_GLIDEN}/convert.cpp)
add_dependencies(rmg_endian_test rmg_endian_gen)
target_include_directories(rmg_endian_test PRIVATE ${RMG_ENDIAN_GEN} ${RMG_ENDIAN_TEST} ${RMG_ENDIAN_GLIDEN}
    ${RMG_ENDIAN_GLIDEN}/inc)
# M64P_BIG_ENDIAN selects the big endian rules in endian_rdram.h (all XOR swizzles are 0).
target_compile_definitions(rmg_endian_test PRIVATE M64P_BIG_ENDIAN ENDIAN_CUR_BUILD)
target_compile_options(rmg_endian_test PRIVATE -O2 -w)
target_link_libraries(rmg_endian_test PRIVATE wut)
wut_create_rpx(rmg_endian_test)

# Negative check: the same test built with a deliberately inverted 16 bit TMEM conversion (see endian_stubs.h). On big
# endian it must print FAIL for the TMEM cases.
add_executable(rmg_endian_test_mutant ${RMG_ENDIAN_TEST}/endian_main.cpp ${RMG_ENDIAN_TEST}/endian_bits.cpp
    ${RMG_ENDIAN_GLIDEN}/convert.cpp)
add_dependencies(rmg_endian_test_mutant rmg_endian_gen)
target_include_directories(rmg_endian_test_mutant PRIVATE ${RMG_ENDIAN_GEN} ${RMG_ENDIAN_TEST} ${RMG_ENDIAN_GLIDEN}
    ${RMG_ENDIAN_GLIDEN}/inc)
target_compile_definitions(rmg_endian_test_mutant PRIVATE M64P_BIG_ENDIAN ENDIAN_CUR_BUILD ENDIAN_MUTANT_FLIP_LE16)
target_compile_options(rmg_endian_test_mutant PRIVATE -O2 -w)
target_link_libraries(rmg_endian_test_mutant PRIVATE wut)
wut_create_rpx(rmg_endian_test_mutant)
