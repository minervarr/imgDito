# libjpeg-turbo via ExternalProject (its CMakeLists refuses add_subdirectory).
# MUST be included BEFORE img_decode_kit is added: that library checks
# `if(TARGET turbojpeg-static)` at configure time.
include(ExternalProject)
set(IMGDITO_ROOT ${CMAKE_CURRENT_LIST_DIR}/..)
set(TURBOJPEG_INSTALL_DIR ${CMAKE_BINARY_DIR}/libjpeg-turbo-install)
set(TURBOJPEG_BYPRODUCT ${TURBOJPEG_INSTALL_DIR}/lib/libturbojpeg.a)

set(_tj_args
    -G${CMAKE_GENERATOR}
    -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_INSTALL_LIBDIR=lib
    -DENABLE_SHARED=OFF
    -DENABLE_STATIC=ON
    -DWITH_TURBOJPEG=ON
    -DWITH_TOOLS=OFF
    -DWITH_TESTS=OFF
    -DWITH_JAVA=OFF
    -DCMAKE_POSITION_INDEPENDENT_CODE=ON
    -DCMAKE_INSTALL_PREFIX=${TURBOJPEG_INSTALL_DIR})
if(ANDROID)
    list(APPEND _tj_args
        -DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE}
        -DANDROID_ABI=${ANDROID_ABI}
        -DANDROID_PLATFORM=${ANDROID_PLATFORM}
        -DANDROID_NDK=${ANDROID_NDK}
        -DCMAKE_ANDROID_ARCH_ABI=${ANDROID_ABI}
        -DCMAKE_SYSTEM_NAME=Android
        -DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM})
else()
    list(APPEND _tj_args
        -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
        -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER})
endif()

ExternalProject_Add(libjpeg_turbo_ext
    SOURCE_DIR ${IMGDITO_ROOT}/third_party/libjpeg-turbo
    CMAKE_ARGS ${_tj_args}
    INSTALL_DIR ${TURBOJPEG_INSTALL_DIR}
    BUILD_BYPRODUCTS ${TURBOJPEG_BYPRODUCT})

add_library(turbojpeg-static STATIC IMPORTED GLOBAL)
file(MAKE_DIRECTORY ${TURBOJPEG_INSTALL_DIR}/include)
set_target_properties(turbojpeg-static PROPERTIES
    IMPORTED_LOCATION ${TURBOJPEG_BYPRODUCT}
    INTERFACE_INCLUDE_DIRECTORIES ${TURBOJPEG_INSTALL_DIR}/include)
add_dependencies(turbojpeg-static libjpeg_turbo_ext)
