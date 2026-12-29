#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <opencv2/core.hpp>
#include <stdexcept>
#include <string>
#include <vector>

#include "traffic/engine.hpp"
#include "traffic/preprocess.hpp"

namespace {

const std::string kEnginePath = PROJECT_ROOT "/models/yolov8s-960-fp16.engine";

TEST(Engine, ThrowsIfTheFileIsMissing) {
    EXPECT_THROW(traffic::Engine("missing.engine"), std::runtime_error);
}

TEST(Engine, FindsNothingInAnEmptyImage) {
    if (!std::filesystem::exists(kEnginePath)) {
        GTEST_SKIP() << "Build the engine first";
    }
    traffic::Engine engine(kEnginePath);
    const cv::Mat gray(960, 960, CV_8UC3, cv::Scalar::all(114));

    const auto output = engine.run(traffic::to_tensor(gray));

    ASSERT_EQ(output.size(), 84U * 18900U);
    const auto scores = output.subspan(4 * 18900);
    EXPECT_GT(std::ranges::max(scores), 0.0F);
    EXPECT_LT(std::ranges::max(scores), 0.25F);
}

TEST(Engine, RejectsAnImageOfAnotherSize) {
    if (!std::filesystem::exists(kEnginePath)) {
        GTEST_SKIP() << "Build the engine first";
    }
    traffic::Engine engine(kEnginePath);

    EXPECT_THROW((void)engine.run(std::vector<float>(10)), std::invalid_argument);
}

}
