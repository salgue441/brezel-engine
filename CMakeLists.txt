cmake_minimum_required(VERSION 3.28)
project(brezel VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# We do not use C++ modules; skipping the dependency scan avoids needing clang-scan-deps.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake)

option(BREZEL_BUILD_TESTS "Build unit tests" ON)
option(BREZEL_BUILD_APPS "Build applications (sandbox)" ON)
option(BREZEL_WARNINGS_AS_ERRORS "Treat warnings as errors" ON)

include(BrezelWarnings)
include(Dependencies)

add_subdirectory(engine/core)
add_subdirectory(engine/platform)
add_subdirectory(engine/rhi)
add_subdirectory(engine/reflect)
add_subdirectory(engine/scene)
add_subdirectory(engine/world)
add_subdirectory(engine/assets)
add_subdirectory(engine/ui)
add_subdirectory(engine/editor)

if(BREZEL_BUILD_APPS)
    add_subdirectory(apps/sandbox)
    add_subdirectory(apps/editor)
endif()

if(BREZEL_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
