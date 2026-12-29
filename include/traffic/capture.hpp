#pragma once

#include <chrono>
#include <cstdint>
#include <opencv2/core.hpp>
#include <opencv2/videoio.hpp>
#include <optional>
#include <string>

#include "traffic/frame_clock.hpp"

namespace traffic {

// Copies share the same pixels, use image.clone() if you need your own
struct Frame {
    cv::Mat image;                           // BGR
    std::chrono::microseconds timestamp{0};  // since the start of the video
    std::int64_t index = 0;
};

// Reads frames from a video file or an rtsp:// stream
class Capture {
public:
    // Throws std::runtime_error if it can't open the source
    explicit Capture(const std::string& uri);

    // Empty when the video ends
    [[nodiscard]] std::optional<Frame> next();
    [[nodiscard]] static int broken_images();

private:
    bool open();
    void reconnect();

    std::string uri_;
    bool live_;
    cv::VideoCapture source_;
    std::int64_t next_index_ = 0;
    FrameClock clock_{0.0};
    std::chrono::microseconds last_camera_time_{0};
    std::chrono::microseconds offset_{0};
    std::chrono::steady_clock::time_point start_;
};
}  // namespace traffic
