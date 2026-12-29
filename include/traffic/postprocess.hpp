#pragma once

#include <opencv2/core.hpp>
#include <span>
#include <string_view>
#include <vector>

#include "traffic/config.hpp"
#include "traffic/preprocess.hpp"

namespace traffic {

struct Detection {
    cv::Rect2f box;
    int class_id = 0;
    float confidence = 0.0F;
};

[[nodiscard]] float iou(const cv::Rect2f& first_box, const cv::Rect2f& second_box);

[[nodiscard]] std::vector<Detection> read_detections(std::span<const float> output,
                                                     const Letterbox& letterbox,
                                                     const DetectionConfig& config);

[[nodiscard]] std::vector<Detection> nms(std::vector<Detection> detections, float iou_threshold);

void clip(std::vector<Detection>& detections, cv::Size image);

void keep_in_zone(std::vector<Detection>& detections, const std::vector<cv::Point2f>& zone,
                  cv::Size image);

[[nodiscard]] std::string_view vehicle_type(int class_id);

}
