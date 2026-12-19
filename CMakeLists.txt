cmake_minimum_required(VERSION 3.25)

if(WIN32 AND CMAKE_GENERATOR MATCHES "Ninja")
    set(CMAKE_NINJA_CMCLDEPS_RC 0)
endif()

project(ModbusTools VERSION 1.0.8 LANGUAGES CXX)
if(WIN32)
    enable_language(RC)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(MODBUS_TOOLS_ENABLE_PARALLEL_COMPILE "Enable parallel compile for MSVC" ON)
option(MODBUS_TOOLS_ENABLE_PCH "Enable precompiled headers" ON)
option(MODBUS_TOOLS_BUILD_TESTS "Build unit tests" OFF)
option(MODBUS_TOOLS_ENABLE_ASAN "Enable AddressSanitizer (ASan) for memory safety" OFF)
option(MODBUS_TOOLS_ENABLE_UBSAN "Enable UndefinedBehaviorSanitizer (UBSan) when supported" OFF)
option(MODBUS_TOOLS_ENABLE_CLANG_TIDY "Enable clang-tidy during compilation when available" OFF)
# Controls kDefaultFlushLevel: ON → flush on info, OFF → flush on warn.
# Also gates the flush level (info vs warn) in Logger.cpp.
# Explicitly enable with:
#   cmake -S . -B build_release -DMODBUS_TOOLS_ENABLE_VERBOSE_RUNTIME_LOGS=ON
option(MODBUS_TOOLS_ENABLE_VERBOSE_RUNTIME_LOGS "Flush spdlog on info level (ON) or warn level (OFF)" OFF)

function(modbus_tools_apply_logging_policy target_name)
    if(NOT TARGET ${target_name})
        message(FATAL_ERROR "Target '${target_name}' must exist before applying logging policy")
    endif()

    target_compile_definitions(${target_name} PRIVATE
        MODBUS_TOOLS_ENABLE_VERBOSE_RUNTIME_LOGS=$<IF:$<BOOL:${MODBUS_TOOLS_ENABLE_VERBOSE_RUNTIME_LOGS}>,1,0>
        SPDLOG_ACTIVE_LEVEL=SPDLOG_LEVEL_DEBUG
        $<$<NOT:$<CONFIG:Debug>>:QT_NO_DEBUG_OUTPUT>
    )
endfunction()

function(modbus_tools_disable_exceptions target_name)
    if(NOT TARGET ${target_name})
        message(FATAL_ERROR "Target '${target_name}' must exist before disabling exceptions")
    endif()

    if(MSVC)
        target_compile_options(${target_name} PRIVATE /EHs-c-)
        target_compile_definitions(${target_name} PRIVATE _HAS_EXCEPTIONS=0)
    else()
        target_compile_options(${target_name} PRIVATE -fno-exceptions)
    endif()
endfunction()

if(MSVC)
    foreach(modbus_tools_flag_var
            CMAKE_CXX_FLAGS
            CMAKE_CXX_FLAGS_DEBUG
            CMAKE_CXX_FLAGS_RELEASE
            CMAKE_CXX_FLAGS_RELWITHDEBINFO
            CMAKE_CXX_FLAGS_MINSIZEREL)
        if(DEFINED ${modbus_tools_flag_var})
            foreach(modbus_tools_eh_flag /EHsc /EHs /EHc)
                string(REPLACE "${modbus_tools_eh_flag}" "" ${modbus_tools_flag_var} "${${modbus_tools_flag_var}}")
            endforeach()
            string(REGEX REPLACE "  +" " " ${modbus_tools_flag_var} "${${modbus_tools_flag_var}}")
            string(STRIP "${${modbus_tools_flag_var}}" ${modbus_tools_flag_var})
        endif()
    endforeach()

    if(MODBUS_TOOLS_ENABLE_PARALLEL_COMPILE)
        add_compile_options(/utf-8 /MP)
    else()
        add_compile_options(/utf-8)
    endif()

    if(MODBUS_TOOLS_ENABLE_ASAN)
        message(STATUS "AddressSanitizer (ASan) enabled for MSVC")
        # ASan requires debug info and non-incremental linking.
        # We'll apply these globally for MSVC to ensure consistency.
        add_compile_options(/fsanitize=address /Zi)
        add_link_options(/DEBUG /INCREMENTAL:NO)
        
        # Note: If LNK4044 persists, it typically means LINK.exe is used instead of CL.exe for linking.
        # In modern CMake, /fsanitize=address is the correct flag for both.
    endif()
endif()

if(MODBUS_TOOLS_ENABLE_UBSAN)
    if(MSVC)
        message(WARNING "MODBUS_TOOLS_ENABLE_UBSAN=ON is not supported on MSVC; continuing without UBSan")
    else()
        message(STATUS "UndefinedBehaviorSanitizer (UBSan) enabled")
        add_compile_options(-fsanitize=undefined -fno-sanitize-recover=undefined)
        add_link_options(-fsanitize=undefined)
    endif()
endif()

if(MODBUS_TOOLS_ENABLE_CLANG_TIDY)
    find_program(MODBUS_TOOLS_CLANG_TIDY_BIN NAMES clang-tidy)
    if(MODBUS_TOOLS_CLANG_TIDY_BIN)
        set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
        set(CMAKE_CXX_CLANG_TIDY
            "${MODBUS_TOOLS_CLANG_TIDY_BIN};--config-file=${CMAKE_SOURCE_DIR}/.clang-tidy"
            CACHE STRING "clang-tidy command line" FORCE)
        message(STATUS "clang-tidy enabled: ${MODBUS_TOOLS_CLANG_TIDY_BIN}")
    else()
        message(WARNING "MODBUS_TOOLS_ENABLE_CLANG_TIDY=ON but clang-tidy was not found; continuing without static analysis")
    endif()
endif()

# Global output directory
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/app)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/app)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# Find Qt6 (>= 6.6 required: territory() replaced the deprecated country())
find_package(Qt6 6.6 REQUIRED COMPONENTS Core Concurrent Network SerialPort Svg Widgets LinguistTools Test)

# Add spdlog
# Check if spdlog exists, if not, we might need to rely on system installed or header only
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/spdlog/CMakeLists.txt")
    set(SPDLOG_NO_EXCEPTIONS ON CACHE BOOL "Disable exceptions in spdlog" FORCE)
    if(WIN32)
        set(SPDLOG_WCHAR_FILENAMES ON CACHE BOOL "Support wchar filenames" FORCE)
    endif()
    add_subdirectory(third_party/spdlog)
    # The static-analysis gate covers first-party code only: a global
    # CMAKE_CXX_CLANG_TIDY also reaches vendored sources, whose findings
    # (analyzer checks bypass the header filter for the main file) would
    # block CI on third-party code we do not maintain.
    if(TARGET spdlog)
        set_property(TARGET spdlog PROPERTY CXX_CLANG_TIDY "")
    endif()
else()
    message(WARNING "spdlog submodule not found at third_party/spdlog")
endif()

if(MODBUS_TOOLS_BUILD_TESTS)
    enable_testing()
    include(FetchContent)
    
    # GTest CRT compatibility for MSVC
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)

    # Check for local source fallback
    if(DEFINED ENV{GTEST_SOURCE_DIR})
        set(GTEST_SOURCE_DIR $ENV{GTEST_SOURCE_DIR})
        message(STATUS "Using local GTest source: ${GTEST_SOURCE_DIR}")
        if(EXISTS "${GTEST_SOURCE_DIR}/CMakeLists.txt")
            add_subdirectory(${GTEST_SOURCE_DIR} ${CMAKE_BINARY_DIR}/googletest)
        elseif(EXISTS "${GTEST_SOURCE_DIR}/googletest/src/gtest-all.cc" AND
               EXISTS "${GTEST_SOURCE_DIR}/googlemock/src/gmock-all.cc")
            add_library(gtest STATIC "${GTEST_SOURCE_DIR}/googletest/src/gtest-all.cc")
            target_include_directories(gtest
                PUBLIC
                    "${GTEST_SOURCE_DIR}/googletest/include"
                PRIVATE
                    "${GTEST_SOURCE_DIR}/googletest"
            )
            target_link_libraries(gtest PUBLIC Threads::Threads)

            add_library(gmock STATIC "${GTEST_SOURCE_DIR}/googlemock/src/gmock-all.cc")
            target_include_directories(gmock
                PUBLIC
                    "${GTEST_SOURCE_DIR}/googlemock/include"
                    "${GTEST_SOURCE_DIR}/googletest/include"
                PRIVATE
                    "${GTEST_SOURCE_DIR}/googlemock"
                    "${GTEST_SOURCE_DIR}/googletest"
            )
            target_link_libraries(gmock PUBLIC gtest)

            add_library(GTest::gtest ALIAS gtest)
            add_library(GTest::gmock ALIAS gmock)
        else()
            message(FATAL_ERROR "GTEST_SOURCE_DIR does not contain a supported GoogleTest source layout: ${GTEST_SOURCE_DIR}")
        endif()
    else()
        FetchContent_Declare(
          googletest
          URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
          DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        )
        set(FETCHCONTENT_QUIET OFF)
        FetchContent_MakeAvailable(googletest)
    endif()
endif()

if(WIN32)
    set(MODBUS_TOOLS_UPDATER_ENABLED ON)
    set(MODBUS_TOOLS_UPDATER_STATUS "enabled (Windows native target)")
else()
    set(MODBUS_TOOLS_UPDATER_ENABLED OFF)
    set(MODBUS_TOOLS_UPDATER_STATUS "disabled on ${CMAKE_SYSTEM_NAME}; main application builds without updater")
endif()
message(STATUS "Updater target status: ${MODBUS_TOOLS_UPDATER_STATUS}")

if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    set(MODBUS_TOOLS_PLATFORM_OS "windows")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(MODBUS_TOOLS_PLATFORM_OS "macos")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(MODBUS_TOOLS_PLATFORM_OS "linux")
else()
    string(TOLOWER "${CMAKE_SYSTEM_NAME}" MODBUS_TOOLS_PLATFORM_OS)
endif()

set(MODBUS_TOOLS_PLATFORM_ARCH "${CMAKE_SYSTEM_PROCESSOR}")
if(NOT MODBUS_TOOLS_PLATFORM_ARCH)
    set(MODBUS_TOOLS_PLATFORM_ARCH "unknown")
endif()
string(TOLOWER "${MODBUS_TOOLS_PLATFORM_ARCH}" MODBUS_TOOLS_PLATFORM_ARCH)
if(MODBUS_TOOLS_PLATFORM_ARCH MATCHES "^(amd64|x86_64)$")
    set(MODBUS_TOOLS_PLATFORM_ARCH "x86_64")
elseif(MODBUS_TOOLS_PLATFORM_ARCH MATCHES "^(arm64|aarch64)$")
    set(MODBUS_TOOLS_PLATFORM_ARCH "arm64")
endif()

set(MODBUS_TOOLS_PLATFORM "${MODBUS_TOOLS_PLATFORM_OS}-${MODBUS_TOOLS_PLATFORM_ARCH}")

# Add subdirectories
add_subdirectory(infra)
add_subdirectory(core)
add_subdirectory(ui)
add_subdirectory(app)
if(MODBUS_TOOLS_UPDATER_ENABLED)
    add_subdirectory(updater)
endif()

if(MODBUS_TOOLS_BUILD_TESTS)
    add_subdirectory(tests)
endif()

foreach(modbus_tools_target IN ITEMS infra_platform infra core ui Modbus-Tools)
    modbus_tools_disable_exceptions(${modbus_tools_target})
endforeach()

if(TARGET updater)
    modbus_tools_disable_exceptions(updater)
endif()

message(STATUS "Exception policy: first-party targets build with exceptions disabled; SPDLOG_NO_EXCEPTIONS=${SPDLOG_NO_EXCEPTIONS}")


# Expected SHA256 of the bundled updater binary. The release pipeline builds
# the `updater` target first, hashes updater.exe, then re-configures with
# -DMODBUS_TOOLS_UPDATER_SHA256=<hash> before building release_bundle
# (two-stage build). An empty value makes verifyUpdaterIntegrity() skip the
# check, which is acceptable only when no updater binary is produced
# (non-Windows platforms) or for development builds.
# Configure-time gate below covers single-config generators (Ninja/Makefiles);
# for multi-config generators (Visual Studio) CMAKE_BUILD_TYPE is empty at
# configure time, so the authoritative enforcement lives in release.yml.
set(MODBUS_TOOLS_UPDATER_SHA256 "" CACHE STRING
    "Expected SHA256 of the bundled updater binary (injected by release CI)")
string(LENGTH "${MODBUS_TOOLS_UPDATER_SHA256}" MODBUS_TOOLS_UPDATER_SHA256_LEN)
if(NOT MODBUS_TOOLS_UPDATER_SHA256 MATCHES "^[0-9a-fA-F]*$" OR MODBUS_TOOLS_UPDATER_SHA256_LEN GREATER 64)
    message(FATAL_ERROR
        "MODBUS_TOOLS_UPDATER_SHA256 must be an empty string or a 64-char hex SHA256 "
        "(got: ${MODBUS_TOOLS_UPDATER_SHA256})")
endif()
if(WIN32 AND CMAKE_BUILD_TYPE STREQUAL "Release" AND MODBUS_TOOLS_UPDATER_SHA256 STREQUAL "")
    message(FATAL_ERROR
        "MODBUS_TOOLS_UPDATER_SHA256 must not be empty for Windows Release builds. "
        "Build the updater target first, hash updater.exe, then re-configure with "
        "-DMODBUS_TOOLS_UPDATER_SHA256=<hash> (two-stage release build).")
endif()

# Full SemVer string embedded as MODBUS_TOOLS_APP_VERSION (supports prerelease
# suffixes like "1.0.8-rc.5" that CMake's numeric project(VERSION) cannot hold).
# Empty defaults to PROJECT_VERSION; release.yml passes "${GITHUB_REF_NAME#v}".
# Local update-check testing can override via -DMODBUS_TOOLS_FULL_VERSION=1.0.6
# without editing project(VERSION).
set(MODBUS_TOOLS_FULL_VERSION "" CACHE STRING
    "Optional full SemVer string for MODBUS_TOOLS_APP_VERSION (defaults to PROJECT_VERSION)")
if(MODBUS_TOOLS_FULL_VERSION STREQUAL "")
    set(MODBUS_TOOLS_RESOLVED_APP_VERSION "${PROJECT_VERSION}")
else()
    if(NOT MODBUS_TOOLS_FULL_VERSION MATCHES "^[0-9]+(\\.[0-9]+)*(-[0-9A-Za-z.-]+)?(\\+[0-9A-Za-z.-]+)?$")
        message(FATAL_ERROR
            "MODBUS_TOOLS_FULL_VERSION must be a valid SemVer string without leading 'v' "
            "(got: ${MODBUS_TOOLS_FULL_VERSION})")
    endif()
    set(MODBUS_TOOLS_RESOLVED_APP_VERSION "${MODBUS_TOOLS_FULL_VERSION}")
endif()
message(STATUS "App version: ${MODBUS_TOOLS_RESOLVED_APP_VERSION} (project=${PROJECT_VERSION})")

# Update checks query GitHub releases; the prerelease filter combines the
# persisted app/updateChannel setting with MODBUS_TOOLS_PRERELEASE env override
# (see core::update::UpdateChecker::resolveIncludePrerelease()), replacing the
# retired MODBUS_TOOLS_INCLUDE_PRERELEASE compile-time option.
set(MODBUS_TOOLS_RELEASES_API_URL "https://api.github.com/repos/mingyucheng692/Modbus-Tools/releases")
set(MODBUS_TOOLS_RELEASES_PAGE_URL "https://github.com/mingyucheng692/Modbus-Tools/releases")

target_compile_definitions(core PRIVATE
    MODBUS_TOOLS_APP_VERSION="${MODBUS_TOOLS_RESOLVED_APP_VERSION}"
    MODBUS_TOOLS_RELEASES_API_URL="${MODBUS_TOOLS_RELEASES_API_URL}"
    MODBUS_TOOLS_RELEASES_PAGE_URL="${MODBUS_TOOLS_RELEASES_PAGE_URL}"
    MODBUS_TOOLS_PLATFORM="${MODBUS_TOOLS_PLATFORM}"
    MODBUS_TOOLS_UPDATER_SHA256="${MODBUS_TOOLS_UPDATER_SHA256}"
)

target_compile_definitions(ui PRIVATE
    MODBUS_TOOLS_APP_VERSION="${MODBUS_TOOLS_RESOLVED_APP_VERSION}"
    MODBUS_TOOLS_RELEASES_API_URL="${MODBUS_TOOLS_RELEASES_API_URL}"
    MODBUS_TOOLS_RELEASES_PAGE_URL="${MODBUS_TOOLS_RELEASES_PAGE_URL}"
    MODBUS_TOOLS_PLATFORM="${MODBUS_TOOLS_PLATFORM}"
)

target_compile_definitions(Modbus-Tools PRIVATE
    MODBUS_TOOLS_APP_VERSION="${MODBUS_TOOLS_RESOLVED_APP_VERSION}"
)

foreach(modbus_tools_target IN ITEMS infra_platform infra core ui Modbus-Tools)
    modbus_tools_apply_logging_policy(${modbus_tools_target})
endforeach()

# Ensure updater is built along with the main application when supported.
if(MODBUS_TOOLS_UPDATER_ENABLED)
    add_dependencies(Modbus-Tools updater)
endif()
