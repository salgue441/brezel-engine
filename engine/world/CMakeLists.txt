add_library(brezel_world
    src/scene_io.cpp
    src/world.cpp)
add_library(brezel::world ALIAS brezel_world)
target_include_directories(brezel_world PUBLIC include)
target_link_libraries(brezel_world PUBLIC brezel::core brezel::reflect EnTT::EnTT)
brezel_target_warnings(brezel_world)
