#pragma once

#include <array>
#include <cstddef>

namespace brezel::ui {

// The last N frame times in milliseconds, kept in a ring so the oldest sample is overwritten.
class FrameHistory {
public:
    static constexpr std::size_t kCapacity = 240;

    void push(float milliseconds) {
        samples_[next_] = milliseconds;
        next_ = (next_ + 1) % kCapacity;
        if (count_ < kCapacity) ++count_;
    }

    std::size_t size() const { return count_; }
    // Index 0 is the oldest retained sample.
    float at(std::size_t i) const { return samples_[(next_ + kCapacity - count_ + i) % kCapacity]; }

    float average() const {
        if (count_ == 0) return 0.0f;
        float sum = 0.0f;
        for (std::size_t i = 0; i < count_; ++i) sum += at(i);
        return sum / static_cast<float>(count_);
    }

    float worst() const {
        float worst = 0.0f;
        for (std::size_t i = 0; i < count_; ++i) worst = at(i) > worst ? at(i) : worst;
        return worst;
    }

    float best() const {
        if (count_ == 0) return 0.0f;
        float best = at(0);
        for (std::size_t i = 1; i < count_; ++i) best = at(i) < best ? at(i) : best;
        return best;
    }

    const float* data() const { return samples_.data(); }
    // Offset into data() of the oldest sample, for plotting the ring in order.
    int oldest_offset() const { return static_cast<int>(count_ < kCapacity ? 0 : next_); }

private:
    std::array<float, kCapacity> samples_{};
    std::size_t next_ = 0;
    std::size_t count_ = 0;
};

} // namespace brezel::ui
