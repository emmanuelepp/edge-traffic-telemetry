#include "traffic/frame_clock.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace traffic {

namespace {

using std::chrono::microseconds;
using std::chrono::milliseconds;

constexpr double kMinRate = 1.0;
constexpr double kMaxRate = 240.0;
constexpr microseconds kWindow = milliseconds(2000);
constexpr microseconds kMaxDelay = milliseconds(600);
constexpr microseconds kMinStep = milliseconds(1);

}

FrameClock::FrameClock(double frames_per_second) : frames_per_second_(frames_per_second) {}

microseconds FrameClock::time(microseconds camera_time) {
    if (!(frames_per_second_ >= kMinRate && frames_per_second_ <= kMaxRate)) {
        return camera_time;
    }
    const double seconds = static_cast<double>(frame_count_++) / frames_per_second_;
    const microseconds even_time(std::llround(seconds * 1e6));
    const microseconds delay = camera_time - even_time;

    if (!samples_.empty() && delay - smallest_delay() > kMaxDelay) {
        samples_.clear();
    }
    samples_.push_back({camera_time, delay});
    while (samples_.front().camera_time < camera_time - kWindow) {
        samples_.pop_front();
    }

    last_time_ = std::max(even_time + smallest_delay(), last_time_ + kMinStep);
    return last_time_;
}

microseconds FrameClock::smallest_delay() const {
    return std::ranges::min_element(samples_, {}, &Sample::delay)->delay;
}

}
