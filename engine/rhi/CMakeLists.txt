add_library(brezel_rhi
    src/context.cpp
    src/swapchain.cpp)
add_library(brezel::rhi ALIAS brezel_rhi)
target_include_directories(brezel_rhi PUBLIC include)
target_link_libraries(brezel_rhi PUBLIC brezel::platform volk::volk)
brezel_target_warnings(brezel_rhi)
