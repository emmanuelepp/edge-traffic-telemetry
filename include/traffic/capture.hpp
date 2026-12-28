#pragma once

#include <chrono>
#include <cstdint>

#include <opencv2/core.hpp>

namespace traffic {

// Copies share the same pixels, use image.clone() if you need your own
struct Frame {
    cv::Mat image;                           // BGR
    std::chrono::microseconds timestamp{0};  // since the start of the video
    std::int64_t index = 0;
};

}  // namespace traffic
