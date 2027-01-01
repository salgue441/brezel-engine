add_executable(sandbox main.cpp)
target_link_libraries(sandbox PRIVATE brezel::platform brezel::rhi)
brezel_target_warnings(sandbox)
