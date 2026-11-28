# Third-party dependencies.
#
# Header/library dependencies of the CLI are pulled in with FetchContent so a
# plain `cmake -B build && cmake --build build` works on every platform with
# nothing but a compiler and git installed. If a dependency is already
# installed system-wide (find_package succeeds) that copy is used instead.

include(FetchContent)
set(FETCHCONTENT_QUIET ON)

# CMake 4 rejects projects declaring compatibility with CMake < 3.5, which
# some dependencies still do (doctest 2.4.11: 3.0, zlib 1.3.1: 2.4.4). This
# tells CMake to treat those declarations as 3.5. Ignored by CMake < 3.27.
if(NOT DEFINED CMAKE_POLICY_VERSION_MINIMUM)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
endif()

# --- CLI11: command-line parsing --------------------------------------------
find_package(CLI11 2.3 CONFIG QUIET)
if(NOT CLI11_FOUND)
    FetchContent_Declare(cli11
        GIT_REPOSITORY https://github.com/CLIUtils/CLI11.git
        GIT_TAG        v2.4.2
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(cli11)
endif()

# --- {fmt}: fast, type-safe formatting --------------------------------------
find_package(fmt 10 CONFIG QUIET)
if(NOT fmt_FOUND)
    FetchContent_Declare(fmt
        GIT_REPOSITORY https://github.com/fmtlib/fmt.git
        GIT_TAG        11.0.2
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(fmt)
endif()

# --- nlohmann/json: machine-readable --json output --------------------------
find_package(nlohmann_json 3.10 CONFIG QUIET)
if(NOT nlohmann_json_FOUND)
    FetchContent_Declare(nlohmann_json
        URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
        URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(nlohmann_json)
endif()

# --- zlib: .gz images ---------------------------------------------------------
set(BOOTFORGE_HAVE_ZLIB OFF)
if(BOOTFORGE_WITH_ZLIB)
    find_package(ZLIB QUIET)
    if(ZLIB_FOUND)
        set(BOOTFORGE_HAVE_ZLIB ON)
        set(BOOTFORGE_ZLIB_TARGET ZLIB::ZLIB)
    elseif(BOOTFORGE_FETCH_ZLIB)
        set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)
        FetchContent_Declare(zlib
            URL https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz
            URL_HASH SHA256=9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
        FetchContent_MakeAvailable(zlib)
        target_include_directories(zlibstatic INTERFACE
            $<BUILD_INTERFACE:${zlib_SOURCE_DIR}>
            $<BUILD_INTERFACE:${zlib_BINARY_DIR}>)
        set(BOOTFORGE_HAVE_ZLIB ON)
        set(BOOTFORGE_ZLIB_TARGET zlibstatic)
    endif()
endif()

# --- liblzma: .xz images (optional) ------------------------------------------
set(BOOTFORGE_HAVE_LZMA OFF)
if(BOOTFORGE_WITH_LZMA)
    find_package(LibLZMA QUIET)
    if(LIBLZMA_FOUND)
        set(BOOTFORGE_HAVE_LZMA ON)
    endif()
endif()

# --- libzstd: .zst images (optional) -----------------------------------------
set(BOOTFORGE_HAVE_ZSTD OFF)
if(BOOTFORGE_WITH_ZSTD)
    find_package(PkgConfig QUIET)
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(ZSTD QUIET IMPORTED_TARGET libzstd)
        if(ZSTD_FOUND)
            set(BOOTFORGE_HAVE_ZSTD ON)
        endif()
    endif()
endif()
