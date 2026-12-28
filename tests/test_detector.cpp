#include <gtest/gtest.h>

#include <filesystem>
#include <opencv2/core.hpp>

#include "traffic/config.hpp"
#include "traffic/detector.hpp"

namespace {

TEST(Detector, FindsNothingInAnEmptyImage) {
    auto config = traffic::load_config(PROJECT_ROOT "/configs/config.yaml").detection;
    config.engine = PROJECT_ROOT "/" + config.engine;
    if (!std::filesystem::exists(config.engine)) {
        GTEST_SKIP() << "Build the engine first";
    }
    traffic::Detector detector(config);

    const cv::Mat gray(1080, 1920, CV_8UC3, cv::Scalar::all(114));

    EXPECT_TRUE(detector.detect(gray).empty());
}

}
