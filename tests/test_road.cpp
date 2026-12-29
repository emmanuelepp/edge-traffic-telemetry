#include <gtest/gtest.h>

#include <chrono>
#include <opencv2/core.hpp>
#include <vector>

#include "traffic/road.hpp"

namespace {

using std::chrono::milliseconds;

const cv::Size kImage(1000, 600);

cv::Rect2f box_at(float middle, float bottom) {
    return {middle - 50.0F, bottom - 80.0F, 100.0F, 80.0F};
}

std::vector<traffic::Place> drive(float speed, int frames) {
    std::vector<traffic::Place> places;
    for (int frame = 0; frame < frames; ++frame) {
        const float seconds = 0.05F * static_cast<float>(frame);
        places.push_back({milliseconds(50 * frame), {speed * seconds, 2.0F}, 0.8F});
    }
    return places;
}

TEST(Road, TurnsPixelsIntoMeters) {
    traffic::RoadConfig config;
    config.focal = 0.5;
    config.homography = {10, 0, 20, 0, 10, 5, 0, 0, 1};
    const traffic::Road road(config);

    const auto place = road.locate(box_at(600.0F, 400.0F), kImage);

    ASSERT_TRUE(place);
    EXPECT_NEAR(place->x, 22.0F, 1e-3F);
    EXPECT_NEAR(place->y, 7.0F, 1e-3F);
}

TEST(Road, RemovesTheCurveOfTheLens) {
    traffic::RoadConfig config;
    config.distortion = {-0.37, 0.1};
    const traffic::Road road(config);
    const double radius = 0.4 * 0.4 + 0.1 * 0.1;
    const double lens = 1.0 - 0.37 * radius + 0.1 * radius * radius;

    const auto place = road.locate(
        box_at(static_cast<float>(500 + 400 * lens), static_cast<float>(300 + 100 * lens)), kImage);

    ASSERT_TRUE(place);
    EXPECT_NEAR(place->x, 0.4F, 1e-4F);
    EXPECT_NEAR(place->y, 0.1F, 1e-4F);
}

TEST(Road, IgnoresVehiclesCutByTheEdge) {
    const traffic::Road road{traffic::RoadConfig{}};
    EXPECT_FALSE(road.locate({0.0F, 300.0F, 100.0F, 80.0F}, kImage));
    EXPECT_FALSE(road.locate({900.0F, 300.0F, 100.0F, 80.0F}, kImage));
}

TEST(MeasureSpeed, FindsAConstantSpeed) {
    EXPECT_NEAR(traffic::measure_speed(drive(13.0F, 30)).value_or(0.0F), 13.0F, 1e-3F);
}

TEST(MeasureSpeed, IgnoresAFewBadBoxes) {
    auto places = drive(13.0F, 30);
    places[3].position.x -= 4.0F;
    places[17].position.x += 5.0F;
    places[18].position.x += 5.0F;
    places[25] = {places[25].time, {2.0F, 6.0F}, 0.9F};

    EXPECT_NEAR(traffic::measure_speed(places).value_or(0.0F), 13.0F, 0.2F);
}

TEST(MeasureSpeed, NeedsEnoughPlacesAndDistance) {
    EXPECT_FALSE(traffic::measure_speed({}));
    EXPECT_FALSE(traffic::measure_speed(drive(30.0F, 7)));
    EXPECT_FALSE(traffic::measure_speed(drive(2.0F, 50)));
    EXPECT_TRUE(traffic::measure_speed(drive(30.0F, 8)));
}

TEST(MeasureSpeed, RejectsImpossibleSpeeds) {
    EXPECT_FALSE(traffic::measure_speed(drive(60.0F, 30)));
    EXPECT_FALSE(traffic::measure_speed(drive(0.5F, 400)));
    EXPECT_FALSE(traffic::measure_speed(drive(-13.0F, 30)));
    EXPECT_TRUE(traffic::measure_speed(drive(40.0F, 30)));
}

}
