#pragma once

#include <chrono>
#include <cstdint>
#include <deque>

namespace traffic {

class FrameClock {
public:
    explicit FrameClock(double frames_per_second);

    [[nodiscard]] std::chrono::microseconds time(std::chrono::microseconds camera_time);

private:
    struct Sample {
        std::chrono::microseconds camera_time;
        std::chrono::microseconds delay;
    };

    [[nodiscard]] std::chrono::microseconds smallest_delay() const;

    double frames_per_second_;
    std::int64_t frame_count_ = 0;
    std::deque<Sample> samples_;
    std::chrono::microseconds last_time_ = std::chrono::microseconds::min();
};

}
