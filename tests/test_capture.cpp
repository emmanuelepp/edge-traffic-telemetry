#include <gtest/gtest.h>

#include <stdexcept>

#include "traffic/capture.hpp"

namespace {

TEST(Capture, ThrowsIfItCannotOpenTheSource) {
    EXPECT_THROW(traffic::Capture("does/not/exist.mp4"), std::runtime_error);
}

TEST(Capture, ReadsEveryFrameInOrder) {
    const std::string path = ::testing::TempDir() + "traffic_capture.avi";
    cv::VideoWriter writer(path, cv::VideoWriter::fourcc('M', 'J', 'P', 'G'), 20, {64, 48});
    ASSERT_TRUE(writer.isOpened());
    for (int i = 0; i < 20; ++i) {
        writer.write(cv::Mat::zeros(48, 64, CV_8UC3));
    }
    writer.release();

    traffic::Capture capture(path);
    std::chrono::microseconds last{-1};
    int count = 0;
    while (const auto frame = capture.next()) {
        EXPECT_EQ(frame->index, count);
        EXPECT_GT(frame->timestamp, last);
        last = frame->timestamp;
        ++count;
    }
    EXPECT_EQ(count, 20);
}

}  // namespace
