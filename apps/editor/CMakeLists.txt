add_executable(editor
    main.cpp
    scene_setup.cpp)
target_link_libraries(editor PRIVATE brezel::platform brezel::rhi brezel::scene brezel::assets brezel::ui
    brezel::editor)
target_include_directories(editor PRIVATE ${CMAKE_SOURCE_DIR}/apps)
# Shaders, models and fonts are read straight from the source tree so edits are picked up by hot reload.
target_compile_definitions(editor PRIVATE
    BREZEL_SHADER_DIR="${CMAKE_SOURCE_DIR}/assets/shaders"
    BREZEL_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets")
brezel_target_warnings(editor)
