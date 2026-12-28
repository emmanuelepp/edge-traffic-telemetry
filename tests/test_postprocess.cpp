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

}