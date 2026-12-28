#pragma once

#include <opencv2/core.hpp>
#include <vector>

#include "traffic/config.hpp"
#include "traffic/engine.hpp"
#include "traffic/postprocess.hpp"

namespace traffic {

class Detector {
public:
    explicit Detector(const DetectionConfig& config);

    [[nodiscard]] std::vector<Detection> detect(const cv::Mat& image);

private:
    DetectionConfig config_;
    Engine engine_;
};

}
