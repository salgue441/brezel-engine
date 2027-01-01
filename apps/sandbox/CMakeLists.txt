add_executable(sandbox main.cpp)
target_link_libraries(sandbox PRIVATE brezel::platform brezel::rhi brezel::scene brezel::assets brezel::ui)
# Shaders, models and fonts are read straight from the source tree so edits are picked up by hot reload.
target_compile_definitions(sandbox PRIVATE
    BREZEL_SHADER_DIR="${CMAKE_SOURCE_DIR}/assets/shaders"
    BREZEL_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets")
target_include_directories(sandbox PRIVATE ${CMAKE_SOURCE_DIR}/apps)
brezel_target_warnings(sandbox)
