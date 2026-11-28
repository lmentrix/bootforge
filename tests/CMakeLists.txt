include(FetchContent)
find_package(doctest 2.4 CONFIG QUIET)
if(NOT doctest_FOUND)
    FetchContent_Declare(doctest
        GIT_REPOSITORY https://github.com/doctest/doctest.git
        GIT_TAG        v2.4.11
        GIT_SHALLOW    TRUE)
    set(DOCTEST_NO_INSTALL ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(doctest)
endif()

add_executable(bootforge_tests
    main.cpp
    test_util.cpp
    test_hash.cpp
    test_partition.cpp
    test_fat32.cpp
    test_inspector.cpp
    test_writer.cpp
    test_badblocks.cpp)
target_link_libraries(bootforge_tests PRIVATE bootforge::core doctest::doctest)
if(BOOTFORGE_HAVE_ZLIB)
    target_link_libraries(bootforge_tests PRIVATE ${BOOTFORGE_ZLIB_TARGET})
    target_compile_definitions(bootforge_tests PRIVATE BOOTFORGE_HAVE_ZLIB=1)
endif()
if(MSVC)
    target_compile_options(bootforge_tests PRIVATE /utf-8)
endif()

add_test(NAME unit COMMAND bootforge_tests)

# End-to-end checks of the CLI against independent tools (Linux / macOS).
find_program(BASH_EXECUTABLE bash)
if(BASH_EXECUTABLE AND NOT WIN32)
    add_test(NAME cli COMMAND ${BASH_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/cli_test.sh $<TARGET_FILE:bootforge>)
endif()
