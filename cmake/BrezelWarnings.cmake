# Applies the engine's warning level to a target.
# Exceptions stay enabled at the compiler level (the standard library can throw);
# engine code does not use them and reports errors as values (see core/error.hpp).
function(brezel_target_warnings target)
    if(MSVC)
        # External headers (SDL3, doctest) are included with angle brackets; do not warn about their code.
        # /Zc:preprocessor: the conforming preprocessor, needed for variadic macros such as BREZEL_REFLECT.
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus /Zc:preprocessor /external:anglebrackets /external:W0)
        if(BREZEL_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
        # Vulkan structs are initialised as `VkFoo x{VK_STRUCTURE_TYPE_FOO}`, leaving the rest zeroed on purpose.
        target_compile_options(${target} PRIVATE -Wno-missing-field-initializers)
        if(BREZEL_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()
