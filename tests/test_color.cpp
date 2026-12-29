#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <optional>
#include <vector>

#include "traffic/color.hpp"

namespace {

using std::chrono::milliseconds;
using traffic::Color;

constexpr float kRoad = 20.0F;
constexpr float kHaze = 10.0F;
constexpr traffic::ColorConfig kConfig{4.2F, 7.4F};

class LightMeterTest : public ::testing::Test {
protected:
    static double pixel(float light) {
        const double share = light / 100.0;
        return 255.0 *
               (share <= 0.0031308 ? share * 12.92 : 1.055 * std::pow(share, 1.0 / 2.4) - 0.055);
    }

    static cv::Scalar paint(const cv::Vec3f& light, float haze) {
        return {pixel(light[0] + haze), pixel(light[1] + haze), pixel(light[2] + haze)};
    }

    static traffic::Track vehicle(float x) {
        traffic::Track track;
        track.box = {x, 200.0F, 320.0F, 160.0F};
        return track;
    }

    std::optional<cv::Vec3f> see(int ms, const std::optional<cv::Vec3f>& light, float x = 240.0F,
                                 float haze = kHaze) {
        cv::Mat image(480, 800, CV_8UC3, paint(cv::Vec3f::all(kRoad), haze));
        std::vector<traffic::Track> tracks;
        if (light) {
            tracks.push_back(vehicle(x));
            cv::rectangle(image, cv::Rect(tracks[0].box), paint(*light, haze), cv::FILLED);
        }
        meter_.measure(image, milliseconds(ms), tracks);
        return tracks.empty() ? std::nullopt : tracks[0].light;
    }

    traffic::LightMeter meter_;
};

TEST_F(LightMeterTest, RemovesTheHazeLearnedFromADarkVehicle) {
    see(0, std::nullopt);
    see(1000, cv::Vec3f(0.0F, 0.0F, 0.0F));

    const auto light = see(2000, cv::Vec3f(2.0F, 5.0F, 12.0F));

    ASSERT_TRUE(light);
    EXPECT_NEAR((*light)[0], 2.0F, 0.3F);
    EXPECT_NEAR((*light)[1], 5.0F, 0.3F);
    EXPECT_NEAR((*light)[2], 12.0F, 0.3F);
}

TEST_F(LightMeterTest, FollowsTheHazeWhenItGrows) {
    see(0, std::nullopt);
    see(1000, cv::Vec3f(0.0F, 0.0F, 0.0F));
    const float before = (*see(2000, cv::Vec3f::all(5.0F), 240.0F, 20.0F))[1];
    for (int ms = 3000; ms <= 1800000; ms += 1000) {
        see(ms, std::nullopt, 240.0F, 20.0F);
    }

    const float after = (*see(1801000, cv::Vec3f::all(5.0F), 240.0F, 20.0F))[1];

    EXPECT_NEAR(before, 15.0F, 0.3F);
    EXPECT_LT(after, 1.0F);
}

TEST_F(LightMeterTest, DoesNotLearnFromAVehicleInTheFirstImage) {
    EXPECT_FALSE(see(0, cv::Vec3f::all(60.0F)));
    see(1000, std::nullopt);

    const auto light = see(2000, cv::Vec3f::all(60.0F));

    ASSERT_TRUE(light);
    EXPECT_NEAR((*light)[1], 70.0F - 0.75F * 30.0F, 0.5F);
}

TEST_F(LightMeterTest, SkipsAVehicleCutByTheEdge) {
    see(0, std::nullopt);
    EXPECT_FALSE(see(1000, cv::Vec3f::all(5.0F), 0.0F));
    EXPECT_FALSE(see(2000, cv::Vec3f::all(5.0F), 480.0F));
    EXPECT_TRUE(see(3000, cv::Vec3f::all(5.0F), 472.0F));
}

TEST_F(LightMeterTest, StartsAgainWhenTheImageChangesSize) {
    see(0, std::nullopt);
    std::vector<traffic::Track> tracks{vehicle(240.0F)};

    meter_.measure(cv::Mat(1080, 1920, CV_8UC3, cv::Scalar::all(120)), milliseconds(50), tracks);

    EXPECT_FALSE(tracks[0].light);
}

std::optional<Color> color_of(const cv::Vec3f& bgr, int count = 5) {
    return traffic::choose_color(
        std::vector<traffic::Light>(static_cast<std::size_t>(count), {milliseconds(0), bgr, 0.5F}),
        kConfig);
}

TEST(ChooseColor, TellsTheColors) {
    EXPECT_EQ(color_of({1.5F, 1.3F, 1.2F}), Color::kBlack);
    EXPECT_EQ(color_of({5.0F, 5.5F, 5.8F}), Color::kGray);
    EXPECT_EQ(color_of({9.0F, 10.0F, 12.0F}), Color::kWhite);
    EXPECT_EQ(color_of({0.3F, 0.2F, 1.5F}), Color::kRed);
    EXPECT_EQ(color_of({3.0F, 1.0F, 0.8F}), Color::kBlue);
}

TEST(ChooseColor, IgnoresAWeakTint) {
    EXPECT_EQ(color_of({0.9F, 0.9F, 1.2F}), Color::kBlack);
    EXPECT_EQ(color_of({1.4F, 0.9F, 0.9F}), Color::kBlack);
    EXPECT_EQ(color_of({4.0F, 4.8F, 5.9F}), Color::kGray);
    EXPECT_EQ(color_of({6.5F, 5.5F, 5.0F}), Color::kGray);
    EXPECT_EQ(color_of({5.0F, 8.0F, 13.0F}), Color::kWhite);
}

TEST(ChooseColor, NeedsSeveralFrames) {
    EXPECT_FALSE(color_of({9.0F, 10.0F, 12.0F}, 4));
    EXPECT_FALSE(color_of({9.0F, 10.0F, 12.0F}, 0));
}

TEST(ChooseColor, TrustsTheClearFramesMore) {
    std::vector<traffic::Light> lights(4, {milliseconds(0), cv::Vec3f::all(10.0F), 0.9F});
    lights.insert(lights.end(), 6, {milliseconds(0), cv::Vec3f::all(1.0F), 0.2F});
    EXPECT_EQ(traffic::choose_color(lights, kConfig), Color::kWhite);
}

TEST(ChooseColor, HasANameForEachColor) {
    EXPECT_EQ(traffic::color_name(Color::kBlack), "black");
    EXPECT_EQ(traffic::color_name(Color::kGray), "gray");
    EXPECT_EQ(traffic::color_name(Color::kWhite), "white");
    EXPECT_EQ(traffic::color_name(Color::kRed), "red");
    EXPECT_EQ(traffic::color_name(Color::kBlue), "blue");
}

}
