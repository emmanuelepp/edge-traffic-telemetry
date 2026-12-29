#pragma once

#include <chrono>
#include <opencv2/core.hpp>
#include <optional>
#include <vector>

#include "traffic/config.hpp"

namespace traffic {

struct Place {
    std::chrono::microseconds time{0};
    cv::Point2f position;
    float confidence = 0.0F;
};

class Road {
public:
    explicit Road(const RoadConfig& config);

    [[nodiscard]] std::optional<cv::Point2f> locate(const cv::Rect2f& box, cv::Size image) const;

private:
    RoadConfig config_;
};

[[nodiscard]] std::optional<float> measure_speed(std::vector<Place> places);
[[nodiscard]] float to_mph(float meters_per_second);

}
