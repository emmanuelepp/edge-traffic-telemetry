#pragma once

#include <opencv2/core.hpp>
#include <opencv2/core/types.hpp>
#include <span>
#include <vector>

#include "traffic/config.hpp"
#include "traffic/preprocess.hpp"

namespace traffic {

struct Detection {
    cv::Rect2f box;
    int class_id = 0;
    float confidence = 0.0F;
};

[[nodiscard]] std::vector<Detection> read_detections(std::span<const float> output,
                                                     const Letterbox& letterbox,
                                                     const DetectionConfig& config);
}