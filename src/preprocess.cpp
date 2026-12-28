#include "traffic/preprocess.hpp"

#include <algorithm>
#include <cmath>
#include <opencv2/core.hpp>
#include <opencv2/core/base.hpp>
#include <opencv2/core/mat.hpp>
#include <opencv2/imgproc.hpp>

namespace traffic {
Letterbox letterbox(const cv::Mat& image, int size) {
    const double scale =
        std::min(static_cast<double>(size) / image.cols, static_cast<double>(size) / image.rows);
    const int width = static_cast<int>(std::lrint(image.cols * scale));
    const int height = static_cast<int>(std::lrint(image.rows * scale));

    cv::Mat resized;
    cv::resize(image, resized, {width, height}, 0, 0, cv::INTER_LINEAR);

    Letterbox result;
    result.scale = static_cast<float>(scale);
    result.left = (size - width) / 2;
    result.top = (size - height) / 2;

    cv::copyMakeBorder(resized, result.image, result.top, size - height - result.top, result.left,
                       size - width - result.left, cv::BORDER_CONSTANT, {114, 114, 114});

    return result;
}
}  
