# Dear ImGui (docking) with the SDL3 and Vulkan backends. Third-party code: kept out of the engine's warning level.
add_library(brezel_imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp)
target_include_directories(brezel_imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR})
# Vulkan entry points come from volk through ImGui_ImplVulkan_LoadFunctions; dynamic rendering matches the RHI.
target_compile_definitions(brezel_imgui PUBLIC IMGUI_IMPL_VULKAN_NO_PROTOTYPES IMGUI_IMPL_VULKAN_HAS_DYNAMIC_RENDERING)
target_link_libraries(brezel_imgui PUBLIC Vulkan::Headers PRIVATE SDL3::SDL3)
target_compile_features(brezel_imgui PUBLIC cxx_std_17)

add_library(brezel_ui
    src/theme.cpp
    src/ui.cpp)
add_library(brezel::ui ALIAS brezel_ui)
target_include_directories(brezel_ui PUBLIC include)
target_link_libraries(brezel_ui PUBLIC brezel::core brezel::rhi PRIVATE brezel_imgui SDL3::SDL3)
brezel_target_warnings(brezel_ui)
