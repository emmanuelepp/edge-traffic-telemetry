#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <opencv2/core.hpp>
#include <vector>

#include "traffic/tracker.hpp"

namespace {

using std::chrono::milliseconds;

constexpr float kSpeed = 1000.0F;

class TrackerTest : public ::testing::Test {
protected:
    static traffic::Detection car(float x, float y = 900.0F, float confidence = 0.9F) {
        return {{x, y, 400.0F, 180.0F}, 2, confidence};
    }

    static float position(int ms) { return kSpeed * static_cast<float>(ms) / 1000.0F; }

    std::vector<traffic::Track> see(const std::vector<traffic::Detection>& detections, int ms) {
        return tracker_.update(detections, {2880, 1616}, milliseconds(ms));
    }

    void drive(int from_ms, int to_ms) {
        for (int ms = from_ms; ms <= to_ms; ms += 50) {
            const auto tracks = see({car(position(ms))}, ms);
            ASSERT_EQ(tracks.size(), 1U);
            ASSERT_EQ(tracks[0].id, 1);
        }
    }

    traffic::Tracker tracker_{{0.5F, 3.0F, 1.5F}};
};

TEST_F(TrackerTest, KeepsTheNumberOfAMovingVehicle) {
    drive(0, 1500);

    const auto tracks = see({car(position(1550))}, 1550);

    ASSERT_EQ(tracks.size(), 1U);
    EXPECT_EQ(tracks[0].id, 1);
    EXPECT_EQ(tracks[0].first_seen, milliseconds(0));
    EXPECT_EQ(tracks[0].last_seen, milliseconds(1550));
}

TEST_F(TrackerTest, FindsAVehicleAgainAfterLosingItForASecond) {
    drive(0, 600);
    for (int ms = 650; ms < 1600; ms += 50) {
        EXPECT_TRUE(see({}, ms).empty());
    }

    const auto tracks = see({car(position(1600))}, 1600);

    ASSERT_EQ(tracks.size(), 1U);
    EXPECT_EQ(tracks[0].id, 1);
}

TEST_F(TrackerTest, FindsAVehicleAgainWhenTheVideoSkipsASecond) {
    drive(0, 600);

    const auto tracks = see({car(position(1600))}, 1600);

    ASSERT_EQ(tracks.size(), 1U);
    EXPECT_EQ(tracks[0].id, 1);
}

TEST_F(TrackerTest, ForgetsAVehicleLostForTooLong) {
    drive(0, 200);

    const auto tracks = see({car(position(200))}, 1800);

    ASSERT_EQ(tracks.size(), 1U);
    EXPECT_EQ(tracks[0].id, 2);
}

TEST_F(TrackerTest, FollowsWeakDetectionsButNeverStartsWithOne) {
    EXPECT_TRUE(see({car(0, 900, 0.3F)}, 0).empty());
    EXPECT_EQ(see({car(50)}, 50).size(), 1U);

    const auto tracks = see({car(100, 900, 0.3F)}, 100);

    ASSERT_EQ(tracks.size(), 1U);
    EXPECT_EQ(tracks[0].id, 1);
}

TEST_F(TrackerTest, ForgetsAVehicleThatIsNotClearForTooLong) {
    drive(0, 200);
    for (int ms = 250; ms <= 2200; ms += 50) {
        ASSERT_EQ(see({car(position(200), 900, 0.3F)}, ms).size(), 1U) << ms;
    }

    EXPECT_TRUE(see({car(position(200), 900, 0.3F)}, 2250).empty());
}

TEST_F(TrackerTest, FollowsAStoppedVehicleThatIsClearFromTimeToTime) {
    drive(0, 200);
    for (int ms = 250; ms <= 10000; ms += 50) {
        const float confidence = ms % 1500 == 0 ? 0.6F : 0.3F;
        const auto tracks = see({car(position(200), 900, confidence)}, ms);
        ASSERT_EQ(tracks.size(), 1U) << ms;
        EXPECT_EQ(tracks[0].id, 1) << ms;
    }
}

TEST_F(TrackerTest, DoesNotCountAPartAsAnotherVehicle) {
    drive(0, 300);
    traffic::Detection rear = car(position(350));
    rear.box.width = 200.0F;
    rear.confidence = 0.6F;

    const auto tracks = see({car(position(350)), rear}, 350);

    EXPECT_EQ(tracks.size(), 1U);
}

TEST_F(TrackerTest, KeepsOneNumberWhenABoxSwitchesBetweenPartAndWhole) {
    for (int ms = 0; ms <= 1500; ms += 50) {
        auto whole = car(position(ms));
        whole.box.width = 800.0F;
        whole.confidence = 0.6F;
        auto front = car(position(ms) + 420.0F);
        front.box.width = 380.0F;
        std::vector<traffic::Detection> detections;
        if (ms % 200 != 0) {
            detections.push_back(whole);
        }
        if (ms % 200 != 100) {
            detections.push_back(front);
        }

        const auto tracks = see(detections, ms);

        ASSERT_EQ(tracks.size(), 1U) << ms;
        EXPECT_EQ(tracks[0].id, 1) << ms;
    }
}

TEST_F(TrackerTest, DoesNotFollowAWeakPartOfAnotherVehicle) {
    const auto truck = [](int ms) {
        auto detection = car(position(ms) + 300.0F);
        detection.box.width = 800.0F;
        return detection;
    };
    for (int ms = 0; ms <= 600; ms += 50) {
        ASSERT_EQ(see({car(position(ms)), truck(ms)}, ms).size(), 2U);
    }
    auto part = car(position(650) + 330.0F, 900.0F, 0.2F);
    part.box.width = 220.0F;

    const auto tracks = see({truck(650), part}, 650);

    ASSERT_EQ(tracks.size(), 1U);
    EXPECT_EQ(tracks[0].id, 2);
}

TEST_F(TrackerTest, JoinsTwoNumbersThatFollowTheSameVehicle) {
    ASSERT_EQ(see({car(0), car(250)}, 0).size(), 2U);

    std::vector<traffic::Track> tracks;
    for (int ms = 50; ms <= 1500; ms += 50) {
        const float gap = std::max(40.0F, 250.0F - 0.4F * static_cast<float>(ms));
        tracks = see({car(position(ms)), car(position(ms) + gap)}, ms);
    }

    ASSERT_EQ(tracks.size(), 1U);
    EXPECT_EQ(tracks[0].id, 1);
    EXPECT_EQ(tracks[0].first_seen, milliseconds(0));
    EXPECT_EQ(tracks[0].joined_ids, std::vector<int>{2});
}

TEST_F(TrackerTest, KeepsTheNumbersWhenOneVehiclePassesAnother) {
    for (int ms = 0; ms <= 2000; ms += 50) {
        const auto tracks = see({car(position(ms), 960), car(600 + position(ms) / 4, 860)}, ms);
        ASSERT_EQ(tracks.size(), 2U);
        for (const auto& track : tracks) {
            EXPECT_EQ(track.id, track.box.y > 900 ? 1 : 2);
        }
    }
}

TEST_F(TrackerTest, KeepsTheNumberWhileLeavingTheImage) {
    const cv::Rect2f image(0, 0, 2880, 1616);
    int last_id = 0;
    for (int ms = 1500; position(ms) < 2850; ms += 50) {
        auto detection = car(position(ms));
        detection.box &= image;
        const auto tracks = see({detection}, ms);
        ASSERT_EQ(tracks.size(), 1U);
        last_id = tracks[0].id;
    }
    EXPECT_EQ(last_id, 1);
}

}
