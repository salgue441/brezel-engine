add_executable(brezel_tests
    core/arena_test.cpp
    core/handle_test.cpp
    core/error_test.cpp
    core/log_test.cpp
    core/math_test.cpp
    platform/clock_test.cpp
    platform/input_test.cpp
    main.cpp)
target_link_libraries(brezel_tests PRIVATE brezel::platform doctest::doctest)
brezel_target_warnings(brezel_tests)

include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
doctest_discover_tests(brezel_tests)
