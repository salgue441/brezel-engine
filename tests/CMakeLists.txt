add_executable(brezel_tests
    assets/gltf_test.cpp
    core/arena_test.cpp
    core/handle_test.cpp
    core/error_test.cpp
    core/jobs_test.cpp
    core/log_test.cpp
    core/math_test.cpp
    editor/editor_test.cpp
    editor/gizmo_test.cpp
    platform/clock_test.cpp
    platform/input_test.cpp
    reflect/reflect_test.cpp
    scene/fly_camera_test.cpp
    world/scene_io_test.cpp
    world/world_test.cpp
    main.cpp)
target_link_libraries(brezel_tests PRIVATE brezel::platform brezel::scene brezel::assets brezel::reflect
    brezel::world brezel::editor doctest::doctest)
target_compile_definitions(brezel_tests PRIVATE BREZEL_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets")
brezel_target_warnings(brezel_tests)

include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
doctest_discover_tests(brezel_tests)
