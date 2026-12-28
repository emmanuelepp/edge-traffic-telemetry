#pragma once

#include <opencv2/core.hpp>
#include <opencv2/core/mat.hpp>
#include <vector>

namespace traffic {
struct Letterbox {
    cv::Mat image;
    float scale = 1.0F;
    int left = 0;
    int top = 0;
};

[[nodiscard]] Letterbox letterbox(const cv::Mat& image, int size);
[[nodiscard]] std::vector<float> to_tensor(const cv::Mat& image);
}