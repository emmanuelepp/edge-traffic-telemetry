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
constexpr std::size_t kFramesAhead = 8;
constexpr double kQuickShare = 0.6;
constexpr int kMaxQuickFrames = 3;
constexpr microseconds kMinStep = milliseconds(1);

}

FrameClock::FrameClock(double frames_per_second) : frames_per_second_(frames_per_second) {}

void FrameClock::add(microseconds camera_time) {
    waiting_.push_back({camera_time, camera_time - even_time(added_)});
    ++added_;
}

bool FrameClock::is_ready() const { return waiting_.size() > (has_even_rate() ? kFramesAhead : 0); }

microseconds FrameClock::take() {
    const microseconds smallest = std::ranges::min_element(waiting_, {}, &Sample::delay)->delay;
    if (!delay_ || smallest <= *delay_ || !is_catching_up()) {
        delay_ = smallest;
    }
    const microseconds time =
        has_even_rate() ? even_time(taken_) + *delay_ : waiting_.front().camera_time;
    ++taken_;
    waiting_.pop_front();
    last_time_ = std::max(time, last_time_ + kMinStep);
    return last_time_;
}

void FrameClock::restart(double frames_per_second) {
    const microseconds last_time = last_time_;
    *this = FrameClock(frames_per_second);
    last_time_ = last_time;
}

bool FrameClock::has_even_rate() const {
    return frames_per_second_ >= kMinRate && frames_per_second_ <= kMaxRate;
}

microseconds FrameClock::even_time(std::int64_t frame) const {
    if (!has_even_rate()) {
        return microseconds(0);
    }
    return microseconds(std::llround(static_cast<double>(frame) / frames_per_second_ * 1e6));
}

bool FrameClock::is_catching_up() const {
    const microseconds quick(std::llround(kQuickShare / frames_per_second_ * 1e6));
    int quick_frames = 0;
    for (std::size_t index = 1; index < waiting_.size(); ++index) {
        if (waiting_[index].camera_time - waiting_[index - 1].camera_time < quick) {
            ++quick_frames;
        }
    }
    return quick_frames > kMaxQuickFrames;
}

}
