# Third-party dependencies, fetched at configure time and pinned by tag.
# See docs/adr/0002-build-and-dependencies.md for why this is not vcpkg yet.
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

if(BREZEL_BUILD_TESTS)
    set(DOCTEST_NO_INSTALL ON CACHE BOOL "" FORCE)
    FetchContent_Declare(doctest
        GIT_REPOSITORY https://github.com/doctest/doctest.git
        GIT_TAG v2.4.11
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(doctest)
endif()
