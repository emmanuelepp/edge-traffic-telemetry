#include <gtest/gtest.h>

#include <chrono>
#include <opencv2/core.hpp>
#include <optional>
#include <vector>

#include "traffic/color.hpp"
#include "traffic/counter.hpp"

namespace {

using std::chrono::milliseconds;

constexpr int kCar = 2;
constexpr int kBus = 5;
constexpr int kTruck = 7;

class CounterTest : public ::testing::Test {
protected:
    static traffic::Track vehicle(int id, float center, int class_id = kCar) {
        traffic::Track track;
        track.id = id;
        track.box = {center - 100.0F, 500.0F, 200.0F, 100.0F};
        track.class_id = class_id;
        track.confidence = 0.8F;
        return track;
    }

    std::vector<traffic::Passage> see(int ms, std::vector<traffic::Track> tracks) {
        for (auto& track : tracks) {
            track.last_seen = milliseconds(ms);
        }
        return counter_.update(tracks, {1000, 600}, milliseconds(ms));
    }

    int type_after(const std::vector<int>& classes) {
        int ms = 0;
        for (const int class_id : classes) {
            EXPECT_TRUE(see(ms += 50, {vehicle(1, 300.0F, class_id)}).empty());
        }
        EXPECT_TRUE(see(ms + 50, {vehicle(1, 600.0F, classes.back())}).empty());
        const auto passages = counter_.finish();
        return passages.size() == 1 ? passages[0].class_id : -1;
    }

    static traffic::Track lit(traffic::Track track, float light) {
        track.light = cv::Vec3f::all(light);
        return track;
    }

    std::optional<traffic::Color> color_after(const std::vector<float>& lights) {
        int ms = 0;
        for (const float light : lights) {
            EXPECT_TRUE(see(ms += 50, {lit(vehicle(1, 300.0F), light)}).empty());
        }
        for (int after = 0; after < 100; ++after) {
            (void)see(ms += 50, {lit(vehicle(1, 600.0F), 50.0F)});
        }
        const auto passages = see(ms + 200, {vehicle(1, 600.0F)});
        return passages.size() == 1 ? passages[0].color : std::nullopt;
    }

    traffic::Counter counter_{{0.5F}, 1.5F};
};

TEST_F(CounterTest, CountsAVehicleWhenItLeavesWithTheTimeItCrossed) {
    EXPECT_TRUE(see(0, {vehicle(1, 400.0F)}).empty());
    EXPECT_TRUE(see(50, {vehicle(1, 510.0F)}).empty());
    EXPECT_TRUE(see(100, {vehicle(1, 600.0F)}).empty());
    EXPECT_TRUE(see(1600, {}).empty());

    const auto passages = see(1650, {});

    ASSERT_EQ(passages.size(), 1U);
    EXPECT_EQ(passages[0].number, 1);
    EXPECT_EQ(passages[0].class_id, kCar);
    EXPECT_EQ(passages[0].time, milliseconds(50));
    EXPECT_TRUE(see(1700, {}).empty());
    EXPECT_TRUE(counter_.finish().empty());
    EXPECT_EQ(counter_.total(), 1);
}

TEST_F(CounterTest, CountsAVehicleOnceIfItMovesBackOverTheLine) {
    for (int ms = 0; ms < 500; ms += 50) {
        EXPECT_TRUE(see(ms, {vehicle(1, ms % 100 == 0 ? 490.0F : 510.0F)}).empty());
    }
    EXPECT_EQ(counter_.finish().size(), 1U);
}

TEST_F(CounterTest, CountsEachVehicle) {
    EXPECT_TRUE(see(0, {vehicle(1, 400.0F), vehicle(2, 300.0F)}).empty());
    EXPECT_TRUE(see(50, {vehicle(1, 600.0F), vehicle(2, 450.0F)}).empty());
    EXPECT_TRUE(see(100, {vehicle(1, 800.0F), vehicle(2, 600.0F)}).empty());

    const auto passages = counter_.finish();

    ASSERT_EQ(passages.size(), 2U);
    EXPECT_EQ(passages[0].time, milliseconds(50));
    EXPECT_EQ(passages[1].time, milliseconds(100));
    EXPECT_EQ(passages[1].number, 2);
}

TEST_F(CounterTest, IgnoresVehiclesThatNeverCross) {
    EXPECT_TRUE(see(0, {vehicle(1, 600.0F), vehicle(2, 200.0F)}).empty());
    EXPECT_TRUE(see(50, {vehicle(1, 800.0F), vehicle(2, 400.0F)}).empty());
    EXPECT_TRUE(counter_.finish().empty());
    EXPECT_EQ(counter_.total(), 0);
}

TEST_F(CounterTest, CountsAVehicleHiddenWhileItCrosses) {
    EXPECT_TRUE(see(0, {vehicle(1, 300.0F)}).empty());
    EXPECT_TRUE(see(500, {}).empty());
    EXPECT_TRUE(see(1000, {vehicle(1, 800.0F)}).empty());
    EXPECT_EQ(counter_.finish().size(), 1U);
}

TEST_F(CounterTest, CountsTwoNumbersOfTheSameVehicleOnce) {
    EXPECT_TRUE(see(0, {vehicle(1, 450.0F), vehicle(2, 470.0F)}).empty());
    EXPECT_TRUE(see(50, {vehicle(1, 490.0F), vehicle(2, 510.0F)}).empty());
    EXPECT_TRUE(see(100, {vehicle(1, 540.0F), vehicle(2, 550.0F)}).empty());
    auto joined = vehicle(1, 600.0F);
    joined.joined_ids = {2};

    EXPECT_TRUE(see(150, {joined}).empty());

    EXPECT_EQ(counter_.finish().size(), 1U);
}

TEST_F(CounterTest, CountsBothIfTheyCrossedAtDifferentTimes) {
    EXPECT_TRUE(see(0, {vehicle(1, 450.0F), vehicle(2, 200.0F)}).empty());
    EXPECT_TRUE(see(50, {vehicle(1, 550.0F), vehicle(2, 250.0F)}).empty());
    EXPECT_TRUE(see(1050, {vehicle(2, 550.0F)}).empty());
    auto joined = vehicle(1, 600.0F);
    joined.joined_ids = {2};

    EXPECT_TRUE(see(1100, {joined}).empty());

    EXPECT_EQ(counter_.finish().size(), 2U);
}

TEST_F(CounterTest, DoesNotWaitForAVehicleStoppedAfterTheLine) {
    EXPECT_TRUE(see(0, {vehicle(1, 450.0F)}).empty());
    std::size_t count = 0;
    for (int ms = 50; ms <= 30000; ms += 50) {
        const auto passages = see(ms, {vehicle(1, 550.0F)});
        if (!passages.empty()) {
            EXPECT_EQ(ms, 5100);
            EXPECT_EQ(passages[0].time, milliseconds(50));
        }
        count += passages.size();
    }
    count += counter_.finish().size();
    EXPECT_EQ(count, 1U);
}

TEST_F(CounterTest, DoesNotRepeatAReportedVehicleWhenItsNumbersJoin) {
    EXPECT_TRUE(see(0, {vehicle(1, 480.0F), vehicle(2, 490.0F)}).empty());
    EXPECT_TRUE(see(50, {vehicle(1, 490.0F), vehicle(2, 510.0F)}).empty());
    EXPECT_TRUE(see(200, {vehicle(1, 510.0F), vehicle(2, 520.0F)}).empty());
    EXPECT_EQ(see(5100, {vehicle(1, 520.0F), vehicle(2, 530.0F)}).size(), 1U);
    auto joined = vehicle(1, 540.0F);
    joined.joined_ids = {2};

    EXPECT_TRUE(see(5150, {joined}).empty());

    EXPECT_TRUE(see(5300, {joined}).empty());
    EXPECT_TRUE(counter_.finish().empty());
}

TEST_F(CounterTest, HasNoSpeedWithoutTheRoad) {
    for (int ms = 0; ms <= 1000; ms += 50) {
        EXPECT_TRUE(see(ms, {vehicle(1, 150.0F + 0.5F * static_cast<float>(ms))}).empty());
    }
    const auto passages = counter_.finish();
    ASSERT_EQ(passages.size(), 1U);
    EXPECT_FALSE(passages[0].speed);
}

TEST_F(CounterTest, MeasuresTheSpeedWhenItCrossesNotWhileItWaits) {
    traffic::RoadConfig road;
    road.homography = {40, 0, 0, 0, 40, 0, 0, 0, 1};
    counter_ = traffic::Counter({0.5F}, 1.5F, road);
    for (int ms = 0; ms <= 20000; ms += 50) {
        EXPECT_TRUE(see(ms, {vehicle(1, 110.0F)}).empty());
    }
    for (int ms = 20050; ms <= 24000; ms += 50) {
        const float moved = 0.1F * static_cast<float>(ms - 20000);
        EXPECT_TRUE(see(ms, {vehicle(1, 110.0F + moved)}).empty());
    }
    const auto passages = counter_.finish();
    ASSERT_EQ(passages.size(), 1U);
    EXPECT_NEAR(passages[0].speed.value_or(0.0F), 4.0F, 0.04F);
}

TEST_F(CounterTest, HasNoColorWithoutItsLimits) {
    EXPECT_FALSE(color_after(std::vector<float>(10, 5.0F)));
}

TEST_F(CounterTest, TakesTheColorFromTheLastSecondsBeforeTheLine) {
    counter_ = traffic::Counter({0.5F}, 1.5F, std::nullopt, traffic::ColorConfig{4.0F, 8.0F});
    std::vector<float> lights(100, 1.0F);
    lights.insert(lights.end(), 60, 5.0F);

    EXPECT_EQ(color_after(lights), traffic::Color::kGray);
}

TEST_F(CounterTest, KeepsTheColorWhenTwoNumbersJoin) {
    counter_ = traffic::Counter({0.5F}, 1.5F, std::nullopt, traffic::ColorConfig{4.0F, 8.0F});
    for (int ms = 0; ms < 500; ms += 50) {
        EXPECT_TRUE(see(ms, {vehicle(1, 300.0F), lit(vehicle(2, 300.0F), 10.0F)}).empty());
    }
    auto joined = vehicle(1, 600.0F);
    joined.joined_ids = {2};
    EXPECT_TRUE(see(500, {joined}).empty());

    const auto passages = counter_.finish();

    ASSERT_EQ(passages.size(), 1U);
    EXPECT_EQ(passages[0].color, traffic::Color::kWhite);
}

TEST_F(CounterTest, KeepsTheTypeWithOneWrongFrame) {
    EXPECT_EQ(type_after({kCar, kCar, kCar, kTruck, kCar, kCar}), kCar);
}

TEST_F(CounterTest, TakesATruckOftenSeenAsACar) {
    EXPECT_EQ(type_after({kCar, kTruck, kCar, kBus, kTruck, kCar}), kTruck);
}

}
