add_library(brezel_assets
    src/gltf.cpp)
add_library(brezel::assets ALIAS brezel_assets)
target_include_directories(brezel_assets PUBLIC include)
target_link_libraries(brezel_assets PUBLIC brezel::core brezel::rhi PRIVATE tinygltf)
brezel_target_warnings(brezel_assets)
