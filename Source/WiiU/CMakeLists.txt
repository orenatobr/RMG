cmake_minimum_required(VERSION 3.13)
project(rmg_wiiu C CXX)
include("$ENV{DEVKITPRO}/cmake/WiiU.cmake")
include(cmake/MupenCore.cmake)

# Milestone 1: boot a ROM with the core's dummy plugins and log VI frames.
add_executable(rmg_core_boot tests/core_boot.c)
target_link_libraries(rmg_core_boot PRIVATE m64p_core wut)
wut_create_rpx(rmg_core_boot)
