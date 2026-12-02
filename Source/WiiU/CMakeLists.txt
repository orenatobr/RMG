cmake_minimum_required(VERSION 3.13)
project(rmg_wiiu C CXX)
include("$ENV{DEVKITPRO}/cmake/WiiU.cmake")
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
