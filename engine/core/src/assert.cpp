#include "brezel/core/assert.hpp"

#include "brezel/core/log.hpp"

#include <cstdlib>

#if defined(_MSC_VER)
#include <intrin.h>
#endif

namespace brezel::detail {

[[noreturn]] void assertion_failed(const char* expr, const char* message, std::source_location where) {
    log(LogLevel::error, "assert", "{}:{} in {}: '{}' failed {}", where.file_name(), where.line(),
        where.function_name(), expr, message);
#if defined(_MSC_VER)
    __debugbreak();
#endif
    std::abort();
}

} // namespace brezel::detail
