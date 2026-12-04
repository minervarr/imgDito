cmake_minimum_required(VERSION 3.22.1)
project(imgdito LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(cmake/TurboJpeg.cmake)   # before img_decode_kit

add_subdirectory(framework/vk_canvas/first_party/img_decode_kit/core
                 ${CMAKE_BINARY_DIR}/img_decode_kit)

set(FT_DISABLE_PNG       ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ  ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI    ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2     ON CACHE BOOL "" FORCE)
add_subdirectory(framework/vk_canvas/first_party/vulkan_font_engine/third_party/freetype
                 ${CMAKE_BINARY_DIR}/freetype)

find_package(ZLIB REQUIRED)

# archive_engine: arc_fs only (arc_archive would download libarchive).
set(ARC_BUILD_ARCHIVE OFF CACHE BOOL "" FORCE)
set(ARC_BUILD_NET     OFF CACHE BOOL "" FORCE)
set(ARC_BUILD_TAG     OFF CACHE BOOL "" FORCE)
set(ARC_BUILD_FS      ON  CACHE BOOL "" FORCE)
add_subdirectory(framework/archive_engine/core ${CMAKE_BINARY_DIR}/archive_engine)

add_subdirectory(core)
enable_testing()

# UI-free GUI logic (picker model, ...) tested on Linux; the vk_canvas screens build only for Android.
add_library(imgdito_gui_model STATIC gui/picker_model.cc gui/export_worker.cc)
target_include_directories(imgdito_gui_model PUBLIC gui)
target_link_libraries(imgdito_gui_model PUBLIC arc_fs imgdito_core)
file(GLOB IMGDITO_GUI_TEST_SOURCES CONFIGURE_DEPENDS gui/tests/*_test.cc)
add_executable(imgdito_gui_tests core/tests/test_main.cc ${IMGDITO_GUI_TEST_SOURCES})
target_include_directories(imgdito_gui_tests PRIVATE core/tests)
target_link_libraries(imgdito_gui_tests PRIVATE imgdito_gui_model imgdito_core)
foreach(t ${IMGDITO_GUI_TEST_SOURCES})
    get_filename_component(stem ${t} NAME_WE)
    string(REGEX REPLACE "_test$" "" stem ${stem})
    add_test(NAME ${stem} COMMAND imgdito_gui_tests ${stem}_test)
endforeach()
