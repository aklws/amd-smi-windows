cmake_minimum_required(VERSION 3.20)
project(amd-smi-windows VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ADLX SDK location: -DADLX_ROOT=/path/to/ADLX, or ./vendor/ADLX, or sibling ../adlx-sdk
if(DEFINED ADLX_ROOT)
    set(ADLX_DIR "${ADLX_ROOT}")
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/vendor/ADLX/SDK")
    set(ADLX_DIR "${CMAKE_CURRENT_SOURCE_DIR}/vendor/ADLX")
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../adlx-sdk/SDK")
    set(ADLX_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../adlx-sdk")
else()
    message(FATAL_ERROR
        "ADLX SDK not found. Pass -DADLX_ROOT=<path>, run fetch-adlx-sdk.sh, "
        "or clone https://github.com/GPUOpen-LibrariesAndSDKs/ADLX next to this repo.")
endif()
message(STATUS "Using ADLX SDK: ${ADLX_DIR}")

# ADLX ships no import lib; ADLXHelper resolves amdadlx64.dll via LoadLibraryEx.
# Compile the header-only interfaces plus the two platform shims.
add_library(adlx STATIC
    ${ADLX_DIR}/SDK/ADLXHelper/Windows/Cpp/ADLXHelper.cpp
    ${ADLX_DIR}/SDK/Platform/Windows/WinAPIs.cpp
)
target_include_directories(adlx PUBLIC
    ${ADLX_DIR}/SDK
    ${ADLX_DIR}/SDK/ADLXHelper/Windows/Cpp
    ${ADLX_DIR}/SDK/Include
    ${ADLX_DIR}
)
target_compile_definitions(adlx PUBLIC UNICODE _UNICODE)

# `__declspec(novtable)` is MSVC-only; clang/mingw warn and ignore it.
if(MSVC)
    target_compile_options(adlx PRIVATE /utf-8)
else()
    target_compile_options(adlx PRIVATE -w)
endif()

add_executable(amd-smi
    src/main.cpp
    src/gpudata.cpp
    src/hipdyn.cpp
)
target_link_libraries(amd-smi PRIVATE adlx)
target_include_directories(amd-smi PRIVATE src)

if(WIN32)
    target_link_libraries(amd-smi PRIVATE advapi32 shell32)
endif()

if(MSVC)
    target_compile_options(amd-smi PRIVATE /O2 /utf-8)
else()
    target_compile_options(amd-smi PRIVATE -O2)
endif()

# ---- unit tests (pure logic, no Windows SDK needed) ----
enable_testing()
add_executable(test_logic tests/test_logic.cpp)
target_include_directories(test_logic PRIVATE src)
if(MSVC)
    target_compile_options(test_logic PRIVATE /utf-8)
endif()
add_test(NAME logic COMMAND test_logic)