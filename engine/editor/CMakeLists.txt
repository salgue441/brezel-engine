add_library(brezel_editor
    src/console.cpp
    src/console_panel.cpp
    src/editor.cpp
    src/gizmo.cpp
    src/inspector.cpp
    src/panels.cpp
    src/viewport_panel.cpp)
add_library(brezel::editor ALIAS brezel_editor)
target_include_directories(brezel_editor PUBLIC include)
target_link_libraries(brezel_editor PUBLIC brezel::world brezel::reflect brezel::ui PRIVATE brezel_imgui)
brezel_target_warnings(brezel_editor)
