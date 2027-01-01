# Third-party dependencies, fetched at configure time and pinned by tag.
# See docs/adr/0002-build-and-dependencies.md for why this is not vcpkg yet.
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# CMake 4 refuses projects declaring a minimum below 3.5 (doctest does); allow them.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

# SDL3: window, input, events.
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.2.10
    GIT_SHALLOW TRUE)

if(BREZEL_BUILD_TESTS)
    set(DOCTEST_NO_INSTALL ON CACHE BOOL "" FORCE)
    FetchContent_Declare(doctest
        GIT_REPOSITORY https://github.com/doctest/doctest.git
        GIT_TAG v2.4.11
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(doctest)
endif()

# Vulkan: headers plus volk, which loads the driver at runtime (no Vulkan SDK or import library needed).
set(VOLK_PULL_IN_VULKAN OFF CACHE BOOL "" FORCE)
set(VOLK_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(Vulkan-Headers
    GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git
    GIT_TAG vulkan-sdk-1.3.296.0
    GIT_SHALLOW TRUE)
FetchContent_Declare(volk
    GIT_REPOSITORY https://github.com/zeux/volk.git
    GIT_TAG vulkan-sdk-1.3.296.0
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(Vulkan-Headers)
FetchContent_MakeAvailable(volk)
target_link_libraries(volk PUBLIC Vulkan::Headers)

# Vulkan Memory Allocator is a single header; only download it (its own CMake adds nothing we need).
FetchContent_Declare(vma
    GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
    GIT_TAG v3.2.1
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR brezel-no-cmake)
FetchContent_MakeAvailable(vma)

# GLM: header-only vector and matrix math. SYSTEM keeps its headers out of the engine's warning level.
FetchContent_Declare(glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.1
    GIT_SHALLOW TRUE
    SYSTEM)
set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLM_ENABLE_CXX_17 OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glm)

# tinygltf: glTF 2.0 parsing (bundles its JSON and image decoders). Built as its own small library.
set(TINYGLTF_BUILD_LOADER_EXAMPLE OFF CACHE BOOL "" FORCE)
set(TINYGLTF_BUILD_GL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(TINYGLTF_BUILD_VALIDATOR_EXAMPLE OFF CACHE BOOL "" FORCE)
set(TINYGLTF_BUILD_BUILDER_EXAMPLE OFF CACHE BOOL "" FORCE)
set(TINYGLTF_HEADER_ONLY OFF CACHE BOOL "" FORCE)
set(TINYGLTF_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(tinygltf
    GIT_REPOSITORY https://github.com/syoyo/tinygltf.git
    GIT_TAG v2.9.5
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(tinygltf)

# nlohmann/json: the text format for serialised scenes and settings. Header-only.
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
FetchContent_Declare(nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(nlohmann_json)

# EnTT: the entity-component registry behind World.
FetchContent_Declare(EnTT
    GIT_REPOSITORY https://github.com/skypjack/entt.git
    GIT_TAG v3.16.0
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(EnTT)

# Dear ImGui, docking branch: only downloaded here; engine/ui compiles the core and the SDL3 and Vulkan backends.
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.93.1-docking
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR brezel-no-cmake)
FetchContent_MakeAvailable(imgui)

FetchContent_MakeAvailable(SDL3)

# DXC compiles HLSL to SPIR-V. The copy in the Windows SDK is built without SPIR-V output, so fetch the official
# release. Without it the engine still builds; shaders simply cannot be compiled (set BREZEL_DXC at run time instead).
option(BREZEL_FETCH_DXC "Download the official DXC release for HLSL to SPIR-V compilation" ON)
set(BREZEL_DXC "" CACHE FILEPATH "Path to a SPIR-V-capable dxc executable (overrides the download)")
if(NOT BREZEL_DXC AND BREZEL_FETCH_DXC)
    if(WIN32)
        set(_dxc_url https://github.com/microsoft/DirectXShaderCompiler/releases/download/v1.10.2611/dxc_2026_11_26.zip)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set(_dxc_url https://github.com/microsoft/DirectXShaderCompiler/releases/download/v1.10.2611/linux_dxc_2026_11_25.x86_x64.tar.gz)
    endif()
    if(_dxc_url)
        FetchContent_Declare(dxc URL ${_dxc_url} DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
        FetchContent_MakeAvailable(dxc)
        find_program(_brezel_dxc_found dxc HINTS ${dxc_SOURCE_DIR}/bin/x64 ${dxc_SOURCE_DIR}/bin NO_DEFAULT_PATH)
        if(_brezel_dxc_found)
            set(BREZEL_DXC "${_brezel_dxc_found}" CACHE FILEPATH "" FORCE)
        endif()
    endif()
endif()
if(BREZEL_DXC)
    message(STATUS "DXC: ${BREZEL_DXC}")
else()
    message(STATUS "DXC: not available, shaders cannot be compiled")
endif()
