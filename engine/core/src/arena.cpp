#include "brezel/core/arena.hpp"

#include "brezel/core/assert.hpp"

#include <bit>
#include <cstdint>
#include <utility>

namespace brezel {

Arena::Arena(usize capacity_bytes)
    : block_(std::make_unique_for_overwrite<std::byte[]>(capacity_bytes)), capacity_(capacity_bytes) {}

Arena::Arena(Arena&& other) noexcept
    : block_(std::move(other.block_)), capacity_(std::exchange(other.capacity_, 0)),
      offset_(std::exchange(other.offset_, 0)) {}

Arena& Arena::operator=(Arena&& other) noexcept {
    block_ = std::move(other.block_);
    capacity_ = std::exchange(other.capacity_, 0);
    offset_ = std::exchange(other.offset_, 0);
    return *this;
}

Arena::~Arena() = default;

void* Arena::allocate(usize size, usize alignment) {
    BREZEL_ASSERT(std::has_single_bit(alignment), "alignment must be a power of two");
    // Align the actual address, not just the offset: the block itself is only max_align_t aligned.
    const auto base = reinterpret_cast<std::uintptr_t>(block_.get());
    const std::uintptr_t aligned = (base + offset_ + alignment - 1) & ~(std::uintptr_t{alignment} - 1);
    const usize start = static_cast<usize>(aligned - base);
    if (start > capacity_ || size > capacity_ - start) return nullptr;
    offset_ = start + size;
    return block_.get() + start;
}

void Arena::rewind(Marker marker) {
    BREZEL_ASSERT(marker <= offset_, "cannot rewind forward");
    offset_ = marker;
}

} // namespace brezel
