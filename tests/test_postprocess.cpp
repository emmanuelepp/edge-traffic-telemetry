#include <gtest/gtest.h>

#include <vector>

#include "traffic/postprocess.hpp"

namespace {

TEST(ReadDetections, KeepsOnlyConfidentVehicles) {
    const int count = 3;
    std::vector<float> output(84 * count, 0.0F);
    const auto add = [&](int i, int class_id, float confidence) {
        output[0 * count + i] = 320.0F;
        output[1 * count + i] = 240.0F;
        output[2 * count + i] = 100.0F;
        output[3 * count + i] = 50.0F;
        output[(4 + class_id) * count + i] = confidence;
    };
    add(0, 0, 0.9F);
    add(1, 2, 0.8F);
    add(2, 2, 0.3F);

    traffic::Letterbox letterbox;
    letterbox.scale = 0.5F;
    letterbox.left = 10;
    letterbox.top = 140;

    traffic::DetectionConfig config;
    config.confidence_threshold = 0.5F;
    config.classes = {2, 3, 5, 7};

    const auto detections = traffic::read_detections(output, letterbox, config);

    ASSERT_EQ(detections.size(), 1U);
    EXPECT_EQ(detections[0].class_id, 2);
    EXPECT_FLOAT_EQ(detections[0].confidence, 0.8F);
    EXPECT_FLOAT_EQ(detections[0].box.x, 520.0F);
    EXPECT_FLOAT_EQ(detections[0].box.y, 150.0F);
    EXPECT_FLOAT_EQ(detections[0].box.width, 200.0F);
    EXPECT_FLOAT_EQ(detections[0].box.height, 100.0F);
}

TEST(Nms, KeepsOneBoxPerVehicle) {
    const std::vector<traffic::Detection> detections = {
        {{10, 0, 100, 100}, 7, 0.6F},  // same vehicle, seen as a truck
        {{0, 0, 100, 100}, 2, 0.9F},   // car
        {{50, 0, 100, 100}, 2, 0.8F},  // another car, partly hidden
    };

    const auto kept = traffic::nms(detections, 0.7F);

    ASSERT_EQ(kept.size(), 2U);
    EXPECT_FLOAT_EQ(kept[0].confidence, 0.9F);
    EXPECT_FLOAT_EQ(kept[1].confidence, 0.8F);
}

TEST(Clip, CutsTheBoxAtTheEdgeOfTheImage) {
    std::vector<traffic::Detection> detections = {{{-20, 50, 100, 100}, 2, 0.9F}};

    traffic::clip(detections, {640, 120});

    EXPECT_EQ(detections[0].box, cv::Rect2f(0, 50, 80, 70));
}

TEST(KeepInZone, KeepsTheVehiclesWithTheirWheelsOnTheRoad) {
    const std::vector<cv::Point2f> road = {{0.0F, 0.5F}, {1.0F, 0.5F}, {1.0F, 0.8F}, {0.0F, 0.8F}};
    const std::vector<traffic::Detection> detections = {
        {{100, 300, 200, 300}, 2, 0.9F},
        {{100, 300, 200, 100}, 2, 0.8F},
        {{100, 700, 200, 150}, 2, 0.7F},
        {{900, 600, 100, 100}, 7, 0.6F},
    };

    auto on_road = detections;
    traffic::keep_in_zone(on_road, road, {1000, 1000});

    ASSERT_EQ(on_road.size(), 2U);
    EXPECT_FLOAT_EQ(on_road[0].confidence, 0.9F);
    EXPECT_FLOAT_EQ(on_road[1].confidence, 0.6F);
}

TEST(KeepInZone, KeepsEverythingWithoutAZone) {
    std::vector<traffic::Detection> detections = {{{0, 0, 10, 10}, 2, 0.9F}};

    traffic::keep_in_zone(detections, {}, {1000, 1000});

    EXPECT_EQ(detections.size(), 1U);
}

TEST(VehicleType, NamesTheClassesInTheConfig) {
    EXPECT_EQ(traffic::vehicle_type(2), "car");
    EXPECT_EQ(traffic::vehicle_type(3), "motorcycle");
    EXPECT_EQ(traffic::vehicle_type(5), "bus");
    EXPECT_EQ(traffic::vehicle_type(7), "truck");
    EXPECT_EQ(traffic::vehicle_type(0), "other");
}

}
