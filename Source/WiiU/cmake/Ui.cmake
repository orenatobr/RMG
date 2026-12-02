# UI targets (owner: UI). Included from Source/WiiU/CMakeLists.txt after gx2gl is added.
# rmg_ui is the reusable UI library: it must not include RMG-Core or mupen64plus headers.
# Host-only tests (GL-free) run through tests/run_ui_host_test.sh, not through this file.
file(GLOB RMG_UI_LIB_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/../ui/src/*.cpp)
list(APPEND RMG_UI_LIB_SOURCES ${CMAKE_CURRENT_LIST_DIR}/../ui/generated/font_data.cpp)

add_library(rmg_ui STATIC ${RMG_UI_LIB_SOURCES})
target_include_directories(rmg_ui PUBLIC ${CMAKE_CURRENT_LIST_DIR}/../ui/include)
target_link_libraries(rmg_ui PUBLIC gx2gl33 wut)

add_executable(rmg_ui_demo ui/demo/ui_demo.cpp)
target_link_libraries(rmg_ui_demo PRIVATE rmg_ui)
wut_create_rpx(rmg_ui_demo)
