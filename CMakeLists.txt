cmake_minimum_required(VERSION 3.21)

project(bootforge
    VERSION 0.1.0
    DESCRIPTION "A fast, safe, cross-platform bootable USB creator"
    HOMEPAGE_URL "https://github.com/lmentrix/bootforge"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(BOOTFORGE_BUILD_CLI      "Build the bootforge command-line tool"     ON)
option(BOOTFORGE_BUILD_TESTS    "Build the unit test suite"                 ${PROJECT_IS_TOP_LEVEL})
option(BOOTFORGE_BUILD_EXAMPLES "Build the library usage examples"          ${PROJECT_IS_TOP_LEVEL})
option(BOOTFORGE_WITH_ZLIB    "Support .gz images (zlib)"                  ON)
option(BOOTFORGE_WITH_LZMA    "Support .xz images (liblzma), if available" ON)
option(BOOTFORGE_WITH_ZSTD    "Support .zst images (libzstd), if available" ON)
option(BOOTFORGE_FETCH_ZLIB   "Download and build zlib if not installed"   ON)
option(BOOTFORGE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors"   OFF)

# Fully static MSVC runtime for a single self-contained .exe — set globally
# so fetched dependencies (fmt, zlib) use the same runtime.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(Dependencies)

# --------------------------------------------------------------------------
# libbootforge — the reusable core library
# --------------------------------------------------------------------------
set(BOOTFORGE_SOURCES
    src/util/format.cpp
    src/util/random.cpp
    src/platform/drives_common.cpp
    src/hash/crc32.cpp
    src/hash/md5.cpp
    src/hash/sha1.cpp
    src/hash/sha256.cpp
    src/hash/hasher.cpp
    src/io/image_source.cpp
    src/image/inspector.cpp
    src/partition/partition_table.cpp
    src/fs/fat32.cpp
    src/ops/writer.cpp
    src/ops/badblocks.cpp
    src/ops/wipe.cpp
)

if(WIN32)
    list(APPEND BOOTFORGE_SOURCES
        src/platform/win32/block_device_win32.cpp
        src/platform/win32/drives_win32.cpp)
elseif(APPLE)
    list(APPEND BOOTFORGE_SOURCES
        src/platform/posix/block_device_posix.cpp
        src/platform/macos/drives_macos.cpp)
else()
    list(APPEND BOOTFORGE_SOURCES
        src/platform/posix/block_device_posix.cpp
        src/platform/linux/drives_linux.cpp)
endif()

add_library(bootforge_core STATIC ${BOOTFORGE_SOURCES})
add_library(bootforge::core ALIAS bootforge_core)
target_include_directories(bootforge_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_compile_definitions(bootforge_core PUBLIC
    BOOTFORGE_VERSION="${PROJECT_VERSION}")

if(BOOTFORGE_HAVE_ZLIB)
    target_link_libraries(bootforge_core PRIVATE ${BOOTFORGE_ZLIB_TARGET})
    target_compile_definitions(bootforge_core PRIVATE BOOTFORGE_HAVE_ZLIB=1)
endif()
if(BOOTFORGE_HAVE_LZMA)
    target_link_libraries(bootforge_core PRIVATE LibLZMA::LibLZMA)
    target_compile_definitions(bootforge_core PRIVATE BOOTFORGE_HAVE_LZMA=1)
endif()
if(BOOTFORGE_HAVE_ZSTD)
    target_link_libraries(bootforge_core PRIVATE PkgConfig::ZSTD)
    target_compile_definitions(bootforge_core PRIVATE BOOTFORGE_HAVE_ZSTD=1)
endif()

if(WIN32)
    target_compile_definitions(bootforge_core PUBLIC
        WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE _WIN32_WINNT=0x0A00)
elseif(APPLE)
    target_link_libraries(bootforge_core PRIVATE
        "-framework CoreFoundation" "-framework DiskArbitration")
endif()

if(MSVC)
    target_compile_options(bootforge_core PRIVATE /W4 /utf-8 /permissive-)
else()
    target_compile_options(bootforge_core PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion)
endif()
if(BOOTFORGE_WARNINGS_AS_ERRORS)
    if(MSVC)
        target_compile_options(bootforge_core PRIVATE /WX)
    else()
        target_compile_options(bootforge_core PRIVATE -Werror)
    endif()
endif()

# --------------------------------------------------------------------------
# bootforge — the command-line front end
# --------------------------------------------------------------------------
if(BOOTFORGE_BUILD_CLI)
add_executable(bootforge
    src/cli/main.cpp
    src/cli/commands.cpp
    src/cli/terminal.cpp
    src/cli/safety.cpp)
target_link_libraries(bootforge PRIVATE
    bootforge::core CLI11::CLI11 fmt::fmt nlohmann_json::nlohmann_json)
if(MSVC)
    target_compile_options(bootforge PRIVATE /W4 /utf-8)
elseif(MINGW)
    target_link_options(bootforge PRIVATE -static)
endif()

install(TARGETS bootforge RUNTIME DESTINATION bin)
endif()

if(BOOTFORGE_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

# --------------------------------------------------------------------------
# Tests
# --------------------------------------------------------------------------
if(BOOTFORGE_BUILD_TESTS AND BOOTFORGE_BUILD_CLI)
    enable_testing()
    add_subdirectory(tests)
endif()

message(STATUS "")
message(STATUS "BootForge ${PROJECT_VERSION}")
message(STATUS "  gzip (.gz) support : ${BOOTFORGE_HAVE_ZLIB}")
message(STATUS "  xz   (.xz) support : ${BOOTFORGE_HAVE_LZMA}")
message(STATUS "  zstd (.zst) support: ${BOOTFORGE_HAVE_ZSTD}")
message(STATUS "  tests              : ${BOOTFORGE_BUILD_TESTS}")
message(STATUS "")
