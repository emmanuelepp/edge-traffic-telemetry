#pragma once

#include <opencv2/core.hpp>

namespace traffic {
struct Letterbox {
    cv::Mat image;
    float scale = 1.0F;
    int left = 0;
    int top = 0;
};

[[nodiscard]] Letterbox letterbox(const cv::Mat& image, int size);
}