#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>

namespace traffic {

class FrameClock {
public:
    explicit FrameClock(double frames_per_second);

    void add(std::chrono::microseconds camera_time);
    [[nodiscard]] bool is_ready() const;
    [[nodiscard]] std::chrono::microseconds take();
    void restart(double frames_per_second);

private:
    struct Sample {
        std::chrono::microseconds camera_time;
        std::chrono::microseconds delay;
    };

    [[nodiscard]] bool has_even_rate() const;
    [[nodiscard]] std::chrono::microseconds even_time(std::int64_t frame) const;
    [[nodiscard]] bool is_catching_up() const;

    double frames_per_second_;
    std::int64_t added_ = 0;
    std::int64_t taken_ = 0;
    std::deque<Sample> waiting_;
    std::optional<std::chrono::microseconds> delay_;
    std::chrono::microseconds last_time_ = std::chrono::microseconds::min();
};

}
