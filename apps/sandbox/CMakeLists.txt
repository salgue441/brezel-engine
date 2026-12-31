add_executable(sandbox main.cpp)
target_link_libraries(sandbox PRIVATE brezel::platform)
brezel_target_warnings(sandbox)
