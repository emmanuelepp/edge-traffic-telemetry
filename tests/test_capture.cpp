#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <opencv2/core.hpp>
#include <opencv2/videoio.hpp>
#include <stdexcept>
#include <string>

#include "traffic/capture.hpp"

namespace {

TEST(Capture, ThrowsIfItCannotOpenTheSource) {
    EXPECT_THROW(traffic::Capture(traffic::SourceConfig{"does/not/exist.mp4"}), std::runtime_error);
}

std::string make_video(const std::string& name) {
    std::string path = ::testing::TempDir() + name;
    cv::VideoWriter writer(path, cv::VideoWriter::fourcc('M', 'J', 'P', 'G'), 20, {64, 48});
    for (int i = 0; i < 20; ++i) {
        writer.write(cv::Mat::zeros(48, 64, CV_8UC3));
    }
    return path;
}

TEST(Capture, UsesTheFrameRateOfTheConfig) {
    traffic::SourceConfig source{make_video("traffic_rate.avi")};
    EXPECT_EQ(traffic::Capture(source).next()->timestamp, std::chrono::seconds(0));

    source.fps = 10.0;
    EXPECT_EQ(traffic::Capture(source).next()->timestamp, std::chrono::milliseconds(-400));
}

TEST(Capture, ReadsEveryFrameInOrder) {
    const std::string path = make_video("traffic_capture.avi");

    traffic::Capture capture(traffic::SourceConfig{path});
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

TEST(Capture, CountsTheBrokenImagesInsteadOfPrintingThem) {
    const std::string path = ::testing::TempDir() + "traffic_broken.avi";
    cv::VideoWriter writer(path, cv::VideoWriter::fourcc('X', 'V', 'I', 'D'), 20, {320, 240});
    ASSERT_TRUE(writer.isOpened());
    cv::RNG random(1);
    cv::Mat image(240, 320, CV_8UC3);
    for (int index = 0; index < 20; ++index) {
        random.fill(image, cv::RNG::UNIFORM, 0, 255);
        writer.write(image);
    }
    writer.release();
    const auto middle = static_cast<std::streamoff>(std::filesystem::file_size(path) / 2);
    std::fstream file(path, std::ios::in | std::ios::out | std::ios::binary);
    file.seekp(middle);
    file << std::string(400, '\x55');
    file.close();

    const int before = traffic::Capture::broken_images();
    ::testing::internal::CaptureStderr();
    {
        traffic::Capture capture(traffic::SourceConfig{path});
        while (capture.next()) {
        }
    }

    EXPECT_EQ(::testing::internal::GetCapturedStderr(), "");
    EXPECT_GT(traffic::Capture::broken_images(), before);
}

TEST(Capture, StillPrintsTheOtherVideoErrors) {
    const std::string path = ::testing::TempDir() + "traffic_unfinished.mp4";
    std::ofstream(path, std::ios::binary) << std::string(
        "\0\0\0\x10"
        "ftypisom\0\0\0\0"
        "\0\0\0\x10"
        "mdat\0\0\0\0\0\0\0\0",
        32);

    ::testing::internal::CaptureStderr();
    EXPECT_THROW(traffic::Capture(traffic::SourceConfig{path}), std::runtime_error);

    EXPECT_NE(::testing::internal::GetCapturedStderr().find("moov atom not found"),
              std::string::npos);
}

}  // namespace
