# Applies the engine's warning level to a target.
# Exceptions stay enabled at the compiler level (the standard library can throw);
# engine code does not use them and reports errors as values (see core/error.hpp).
function(brezel_target_warnings target)
    if(MSVC)
        # External headers (SDL3, doctest) are included with angle brackets; do not warn about their code.
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus /external:anglebrackets /external:W0)
        if(BREZEL_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
        if(BREZEL_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()
