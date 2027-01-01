add_executable(sandbox main.cpp)
target_link_libraries(sandbox PRIVATE brezel::platform brezel::rhi)
# Shaders are read straight from the source tree so edits are picked up by hot reload.
target_compile_definitions(sandbox PRIVATE BREZEL_SHADER_DIR="${CMAKE_SOURCE_DIR}/assets/shaders")
brezel_target_warnings(sandbox)
