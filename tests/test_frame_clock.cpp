#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <vector>

#include "traffic/frame_clock.hpp"

namespace {

using std::chrono::milliseconds;

std::vector<int> times_of(const std::vector<int>& camera_times, double rate = 20.0) {
    traffic::FrameClock clock(rate);
    std::vector<int> times;
    const auto take = [&] {
        times.push_back(
            static_cast<int>(std::chrono::duration_cast<milliseconds>(clock.take()).count()));
    };
    for (const int camera_time : camera_times) {
        clock.add(milliseconds(camera_time));
        while (clock.is_ready()) {
            take();
        }
    }
    while (times.size() < camera_times.size()) {
        take();
    }
    return times;
}

std::vector<int> even_times(int first, int last) {
    std::vector<int> times;
    for (int frame = first; frame < last; ++frame) {
        times.push_back(frame * 50);
    }
    return times;
}

std::vector<int> late(std::vector<int> times, std::size_t first, int delay) {
    for (std::size_t frame = first; frame < times.size() && delay > 0; ++frame, delay -= 45) {
        times[frame] += delay;
    }
    return times;
}

TEST(FrameClock, KeepsTheTimeOfEvenFrames) {
    EXPECT_EQ(times_of(even_times(14, 200)), even_times(14, 200));
}

TEST(FrameClock, EvensOutFramesThatArriveLate) {
    const auto even = even_times(0, 200);
    EXPECT_EQ(times_of(late(even, 60, 200)), even);
    EXPECT_EQ(times_of(late(even, 60, 550)), even);
    EXPECT_EQ(times_of(late(even, 60, 1050)), even);
}

TEST(FrameClock, EvensOutADelayBeforeTheLastOneEnds) {
    const auto even = even_times(0, 200);
    EXPECT_EQ(times_of(late(late(even, 60, 500), 67, 400)), even);
}

TEST(FrameClock, RecoversWhenTheVideoStartsLate) {
    const auto even = even_times(0, 100);
    const auto times = times_of(late(even, 0, 500));
    for (std::size_t frame = 4; frame < times.size(); ++frame) {
        EXPECT_EQ(times[frame], even[frame]);
    }
}

TEST(FrameClock, FollowsLostVideoAtOnce) {
    for (const int lost : {6, 10, 40}) {
        auto times = even_times(0, 100);
        const auto after = even_times(100 + lost, 200);
        times.insert(times.end(), after.begin(), after.end());
        EXPECT_EQ(times_of(times), times) << lost;
    }
}

TEST(FrameClock, NeverGoesBack) {
    auto camera_times = even_times(0, 100);
    camera_times[0] = 500;
    const auto times = times_of(late(camera_times, 40, 900), 19.0);
    for (std::size_t frame = 1; frame < times.size(); ++frame) {
        EXPECT_GT(times[frame], times[frame - 1]);
    }
}

TEST(FrameClock, UsesTheCameraTimeWithoutAValidRate) {
    for (const double rate : {0.0, 90000.0}) {
        traffic::FrameClock clock(rate);
        clock.add(milliseconds(40));
        ASSERT_TRUE(clock.is_ready());
        EXPECT_EQ(clock.take(), milliseconds(40));
        clock.add(milliseconds(240));
        EXPECT_EQ(clock.take(), milliseconds(240));
    }
}

TEST(FrameClock, StartsAgainButNeverBeforeTheLastTime) {
    traffic::FrameClock clock(20.0);
    clock.add(milliseconds(5000));
    EXPECT_EQ(clock.take(), milliseconds(5000));

    clock.restart(20.0);
    clock.add(milliseconds(4000));
    clock.add(milliseconds(9000));

    EXPECT_EQ(clock.take(), milliseconds(5001));
    EXPECT_FALSE(clock.is_ready());
}

}
