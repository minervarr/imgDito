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

add_subdirectory(core)
enable_testing()
