find_package(Threads REQUIRED)
add_library(brezel_core
    src/jobs.cpp
    src/log.cpp
    src/arena.cpp
    src/assert.cpp)
add_library(brezel::core ALIAS brezel_core)
target_include_directories(brezel_core PUBLIC include)
target_link_libraries(brezel_core PUBLIC glm::glm Threads::Threads)
target_compile_features(brezel_core PUBLIC cxx_std_23)
brezel_target_warnings(brezel_core)
