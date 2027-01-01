add_library(brezel_rhi
    src/context.cpp
    src/mesh.cpp
    src/pipeline.cpp
    src/render_target.cpp
    src/resources.cpp
    src/shader.cpp
    src/swapchain.cpp)
add_library(brezel::rhi ALIAS brezel_rhi)
target_include_directories(brezel_rhi PUBLIC include)
# SYSTEM so the allocator's large header does not trip the engine's warning level.
target_include_directories(brezel_rhi SYSTEM PRIVATE ${vma_SOURCE_DIR}/include)
target_link_libraries(brezel_rhi PUBLIC brezel::platform volk::volk)
if(BREZEL_DXC)
    target_compile_definitions(brezel_rhi PRIVATE BREZEL_DXC_PATH="${BREZEL_DXC}")
endif()
brezel_target_warnings(brezel_rhi)
