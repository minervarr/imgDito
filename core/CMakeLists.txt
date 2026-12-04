add_library(imgdito_core STATIC
    image_io.cc image_io_stbw.cc watermark.cc compose.cc pdf_writer.cc export.cc)
target_include_directories(imgdito_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
target_link_libraries(imgdito_core PUBLIC img_decode_kit turbojpeg-static freetype ZLIB::ZLIB)

file(GLOB IMGDITO_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/*_test.cc)
if(NOT ANDROID)
    add_executable(imgdito_core_tests tests/test_main.cc ${IMGDITO_TEST_SOURCES})
    target_link_libraries(imgdito_core_tests PRIVATE imgdito_core)
    target_compile_definitions(imgdito_core_tests PRIVATE IMGDITO_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    enable_testing()
    # One CTest entry per test file (runner filters by file name), so `ctest -R image_io` works.
    foreach(t ${IMGDITO_TEST_SOURCES})
        get_filename_component(stem ${t} NAME_WE)
        string(REGEX REPLACE "_test$" "" stem ${stem})
        add_test(NAME ${stem} COMMAND imgdito_core_tests ${stem}_test)
    endforeach()
endif()  # NOT ANDROID
