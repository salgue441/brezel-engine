add_library(brezel_platform
    src/input.cpp
    src/process.cpp
    src/window.cpp
    src/clock.cpp)
add_library(brezel::platform ALIAS brezel_platform)
target_include_directories(brezel_platform PUBLIC include)
target_link_libraries(brezel_platform PUBLIC brezel::core PRIVATE SDL3::SDL3)
brezel_target_warnings(brezel_platform)
