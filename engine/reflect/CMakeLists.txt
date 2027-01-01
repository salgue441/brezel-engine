add_library(brezel_reflect
    src/serialize.cpp)
add_library(brezel::reflect ALIAS brezel_reflect)
target_include_directories(brezel_reflect PUBLIC include)
target_link_libraries(brezel_reflect PUBLIC brezel::core nlohmann_json::nlohmann_json)
brezel_target_warnings(brezel_reflect)
