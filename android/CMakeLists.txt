cmake_minimum_required(VERSION 3.22.1)
project(imgdito_android LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Reached via app/build.gradle's externalNativeBuild.cmake.path; android/ sits beside core/, gui/.
set(REPO_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(NATIVE_APP_GLUE ${ANDROID_NDK}/sources/android/native_app_glue)

# libjpeg-turbo first: img_decode_kit (pulled in by vk_canvas_core) checks for the target at configure time.
include(${REPO_ROOT}/cmake/TurboJpeg.cmake)

# archive_engine: arc_fs only (arc_archive would download libarchive per ABI).
set(ARC_BUILD_ARCHIVE OFF CACHE BOOL "" FORCE)
set(ARC_BUILD_NET     OFF CACHE BOOL "" FORCE)
set(ARC_BUILD_TAG     OFF CACHE BOOL "" FORCE)
set(ARC_BUILD_FS      ON  CACHE BOOL "" FORCE)
add_subdirectory(${REPO_ROOT}/framework/archive_engine/core ${CMAKE_BINARY_DIR}/archive_engine)

# vk_canvas core: also brings img_decode_kit and FreeType (via the font engine).
add_subdirectory(${REPO_ROOT}/framework/vk_canvas/core ${CMAKE_BINARY_DIR}/vk_canvas_core)

find_package(ZLIB REQUIRED)
add_subdirectory(${REPO_ROOT}/core ${CMAKE_BINARY_DIR}/imgdito_core)

# Shaders -> app/src/main/assets/shaders (same list Matrix_Player uses: it includes MSDF text).
set(IMGDITO_SHADER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/app/src/main/assets/shaders)
find_program(IMGDITO_SLANGC slangc HINTS $ENV{VULKAN_SDK}/bin /opt/shader-slang-bin/bin /opt/shader-slang/bin)
if(IMGDITO_SLANGC)
    set(VCE_SLANGC ${IMGDITO_SLANGC} CACHE FILEPATH "" FORCE)
endif()
include(${REPO_ROOT}/framework/vk_canvas/cmake/VceShaders.cmake)
vce_compile_slang(compile_shared_shaders
    ${IMGDITO_SHADER_DIR}
    ${REPO_ROOT}/framework/vk_canvas/first_party/vulkan_font_engine/shaders_src
    composite_vert composite_frag msdf_vert msdf_frag glyph_area glyph_resolve)
vce_compile_slang_stage(compile_shared_compute_shaders
    ${IMGDITO_SHADER_DIR}
    ${REPO_ROOT}/framework/vk_canvas/first_party/vulkan_font_engine/shaders_src
    compute tiling coverage)
vce_compile_slang(compile_vk_canvas_shaders
    ${IMGDITO_SHADER_DIR}
    ${REPO_ROOT}/framework/vk_canvas/shaders_src
    overlay_vert overlay_frag image_vert image_frag shape_vert shape_frag)

# app_shell: Host seam + Android host, JNI plumbing.
set(VK_CANVAS_ANDROID_PLATFORM ${REPO_ROOT}/framework/vk_canvas/platform/android)
set(APP_SHELL_APP_NAME "imgDito" CACHE STRING "" FORCE)
set(APP_SHELL_NATIVE_APP_GLUE_DIR ${NATIVE_APP_GLUE} CACHE PATH "" FORCE)
add_subdirectory(${REPO_ROOT}/framework/vk_canvas/app_shell ${CMAKE_BINARY_DIR}/app_shell)

add_library(imgdito SHARED
    src/main.cc
    ${VK_CANVAS_ANDROID_PLATFORM}/android_platform.cc
    ${REPO_ROOT}/gui/app_window.cc
    ${REPO_ROOT}/gui/simple_picker.cc
    ${REPO_ROOT}/gui/picker_model.cc
    ${REPO_ROOT}/gui/home_view.cc
    ${REPO_ROOT}/gui/editor_view.cc
    ${REPO_ROOT}/gui/export_view.cc
    ${REPO_ROOT}/gui/export_worker.cc
    ${REPO_ROOT}/gui/media_scan.cc
    ${NATIVE_APP_GLUE}/android_native_app_glue.c)
target_include_directories(imgdito PRIVATE ${NATIVE_APP_GLUE} ${VK_CANVAS_ANDROID_PLATFORM} ${REPO_ROOT}/gui)
target_link_libraries(imgdito imgdito_core app_shell app_shell_android arc_fs vk_canvas_core android log z)
add_dependencies(imgdito compile_shared_shaders compile_shared_compute_shaders compile_vk_canvas_shaders)
target_link_options(imgdito PRIVATE -u ANativeActivity_onCreate)

# Bundled font -> assets/fonts (read through the host's AssetReader).
add_custom_command(TARGET imgdito POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${REPO_ROOT}/assets/fonts/Inter-SemiBold.ttf
        ${IMGDITO_SHADER_DIR}/../fonts/Inter-SemiBold.ttf)
