#pragma once

#include "brezel/core/types.hpp"

namespace brezel {

// A generational index. Long-lived references to engine objects are handles, not pointers: a stale handle
// fails a generation check instead of reading freed memory.
template <class Tag> struct Handle {
    u32 index = 0;
    u32 generation = 0; // 0 is never a live generation, so a default-constructed Handle is invalid

    constexpr bool valid() const { return generation != 0; }
    friend constexpr bool operator==(Handle, Handle) = default;
};

} // namespace brezel
