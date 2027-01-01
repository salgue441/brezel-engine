add_library(brezel_scene
    src/fly_camera.cpp)
add_library(brezel::scene ALIAS brezel_scene)
target_include_directories(brezel_scene PUBLIC include)
target_link_libraries(brezel_scene PUBLIC brezel::core brezel::platform)
brezel_target_warnings(brezel_scene)
