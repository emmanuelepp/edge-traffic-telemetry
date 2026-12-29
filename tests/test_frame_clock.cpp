#include <gtest/gtest.h>

#include <chrono>

#include "traffic/frame_clock.hpp"

namespace {

using std::chrono::milliseconds;

int late_by(int frame) {
    const int frames_since_burst = frame % 40;
    return frames_since_burst < 4 ? 200 - 50 * frames_since_burst : 0;
}

TEST(FrameClock, KeepsTheTimeOfEvenFrames) {
    traffic::FrameClock clock(20.0);
    for (int frame = 0; frame < 200; ++frame) {
        EXPECT_EQ(clock.time(milliseconds(700 + frame * 50)), milliseconds(700 + frame * 50));
    }
}

TEST(FrameClock, EvensOutFramesStampedLate) {
    traffic::FrameClock clock(20.0);
    for (int frame = 5; frame < 400; ++frame) {
        EXPECT_EQ(clock.time(milliseconds(frame * 50 + late_by(frame))), milliseconds(frame * 50));
    }
}

TEST(FrameClock, FollowsLostVideoAtOnce) {
    traffic::FrameClock clock(20.0);
    for (int frame = 0; frame < 100; ++frame) {
        EXPECT_EQ(clock.time(milliseconds(frame * 50)), milliseconds(frame * 50));
    }
    for (int frame = 120; frame < 200; ++frame) {
        EXPECT_EQ(clock.time(milliseconds(frame * 50)), milliseconds(frame * 50));
    }
}

TEST(FrameClock, NeverGoesBack) {
    traffic::FrameClock clock(20.0);
    auto last = clock.time(milliseconds(500));
    for (int frame = 1; frame < 100; ++frame) {
        const auto time = clock.time(milliseconds(frame * 50));
        EXPECT_GT(time, last);
        last = time;
    }
    EXPECT_EQ(last, milliseconds(99 * 50));
}

TEST(FrameClock, UsesTheCameraTimeWithoutAValidRate) {
    for (const double rate : {0.0, 90000.0}) {
        traffic::FrameClock clock(rate);
        EXPECT_EQ(clock.time(milliseconds(40)), milliseconds(40));
        EXPECT_EQ(clock.time(milliseconds(240)), milliseconds(240));
    }
}

}
