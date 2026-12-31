#pragma once

#include "brezel/core/types.hpp"

#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace brezel {

// Linear allocator over one block. Allocation is a pointer bump; memory is released all at once by reset(),
// or back to a marker. Destructors are not run, so only trivially destructible types may be created.
class Arena {
public:
    explicit Arena(usize capacity_bytes);
    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;
    Arena(Arena&&) noexcept;
    Arena& operator=(Arena&&) noexcept;
    ~Arena();

    // Returns nullptr when the arena is full.
    void* allocate(usize size, usize alignment = alignof(std::max_align_t));

    template <class T, class... Args> T* create(Args&&... args) {
        static_assert(std::is_trivially_destructible_v<T>, "Arena does not run destructors");
        void* memory = allocate(sizeof(T), alignof(T));
        return memory ? new (memory) T(std::forward<Args>(args)...) : nullptr;
    }

    // Elements are left uninitialised; only for trivially default-constructible types.
    template <class T> T* create_array(usize count) {
        static_assert(std::is_trivially_destructible_v<T>, "Arena does not run destructors");
        static_assert(std::is_trivially_default_constructible_v<T>, "create_array leaves elements uninitialised");
        return static_cast<T*>(allocate(sizeof(T) * count, alignof(T)));
    }

    using Marker = usize;
    Marker mark() const { return offset_; }
    void rewind(Marker marker);
    void reset() { offset_ = 0; }

    usize used() const { return offset_; }
    usize capacity() const { return capacity_; }

private:
    std::unique_ptr<std::byte[]> block_;
    usize capacity_ = 0;
    usize offset_ = 0;
};

} // namespace brezel
