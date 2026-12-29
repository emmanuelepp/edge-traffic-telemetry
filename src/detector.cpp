#include "traffic/detector.hpp"

#include "traffic/preprocess.hpp"

namespace traffic {

Detector::Detector(const DetectionConfig& config) : config_(config), engine_(config.engine) {}

std::vector<Detection> Detector::detect(const cv::Mat& image) {
    const Letterbox square = letterbox(image, config_.imgsz);
    const auto output = engine_.run(to_tensor(square.image));

    auto detections = nms(read_detections(output, square, config_), config_.iou_threshold);
    clip(detections, image.size());
    keep_in_zone(detections, config_.zone, image.size());
    return detections;
}

}
