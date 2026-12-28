#include <gtest/gtest.h>
#include <yaml-cpp/yaml.h>

#include <opencv2/core.hpp>
#include <vector>

#include "traffic/postprocess.hpp"
#include "traffic/preprocess.hpp"

namespace {

// The file comes from tools/export_reference.py
TEST(Reference, FindsTheSameBoxesAsUltralytics) {
    const auto reference = YAML::LoadFile(PROJECT_ROOT "/tests/reference/boxes.json");
    const int imgsz = reference["imgsz"].as<int>();
    const float iou_threshold = reference["iou_threshold"].as<float>();

    traffic::DetectionConfig config;
    config.confidence_threshold = reference["confidence_threshold"].as<float>();
    config.classes = reference["classes"].as<std::vector<int>>();

    for (const auto& frame : reference["frames"]) {
        const cv::Size size(frame["width"].as<int>(), frame["height"].as<int>());
        const auto letterbox = traffic::letterbox(cv::Mat::zeros(size, CV_8UC3), imgsz);
        const auto output = frame["output"].as<std::vector<float>>();

        auto detections =
            traffic::nms(traffic::read_detections(output, letterbox, config), iou_threshold);
        traffic::clip(detections, size);

        const auto expected = frame["boxes"].as<std::vector<std::vector<float>>>();
        ASSERT_EQ(detections.size(), expected.size());
        for (std::size_t index = 0; index < expected.size(); ++index) {
            const auto& box = detections[index].box;
            EXPECT_NEAR(box.x, expected[index][0], 0.01F);
            EXPECT_NEAR(box.y, expected[index][1], 0.01F);
            EXPECT_NEAR(box.br().x, expected[index][2], 0.01F);
            EXPECT_NEAR(box.br().y, expected[index][3], 0.01F);
            EXPECT_NEAR(detections[index].confidence, expected[index][4], 0.001F);
            EXPECT_EQ(detections[index].class_id, static_cast<int>(expected[index][5]));
        }
    }
}

}