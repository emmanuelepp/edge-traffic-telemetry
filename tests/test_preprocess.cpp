#include <gtest/gtest.h>

#include "traffic/preprocess.hpp"

namespace {

TEST(Letterbox, FitsTheCameraFrameInASquare) {
    const cv::Vec3b white(255, 255, 255);
    const cv::Vec3b gray(114, 114, 114);
    const cv::Mat frame(1616, 2880, CV_8UC3, cv::Scalar::all(255));

    const auto result = traffic::letterbox(frame, 640);

    EXPECT_EQ(result.image.size(), cv::Size(640, 640));
    EXPECT_FLOAT_EQ(result.scale, 640.0F / 2880.0F);
    EXPECT_EQ(result.left, 0);
    EXPECT_EQ(result.top, 140);
    EXPECT_EQ(result.image.at<cv::Vec3b>(139, 320), gray);
    EXPECT_EQ(result.image.at<cv::Vec3b>(140, 320), white);
    EXPECT_EQ(result.image.at<cv::Vec3b>(498, 320), white);
    EXPECT_EQ(result.image.at<cv::Vec3b>(499, 320), gray);
}

TEST(Letterbox, RoundsHalvesLikePython) {
    const cv::Mat frame(721, 1280, CV_8UC3, cv::Scalar::all(255));
    EXPECT_EQ(traffic::letterbox(frame, 640).top, 140);
}

TEST(ToTensor, SplitsTheColorsInRgbOrder) {
    const int blue = 255;
    const int green = 51;
    const int red = 0;
    const cv::Mat image(2, 2, CV_8UC3, cv::Scalar(blue, green, red));

    const auto tensor = traffic::to_tensor(image);

    ASSERT_EQ(tensor.size(), 12U);
    for (int i = 0; i < 4; ++i) {
        EXPECT_FLOAT_EQ(tensor[i], 0.0F);      // red
        EXPECT_FLOAT_EQ(tensor[4 + i], 0.2F);  // green
        EXPECT_FLOAT_EQ(tensor[8 + i], 1.0F);  // blue
    }
}

}