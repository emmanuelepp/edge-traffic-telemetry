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

}