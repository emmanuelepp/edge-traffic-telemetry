#include "traffic/postprocess.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>

namespace traffic {

namespace {

float iou(const cv::Rect2f& first_box, const cv::Rect2f& second_box) {
    const float shared_area = (first_box & second_box).area();
    return shared_area / (first_box.area() + second_box.area() - shared_area);
}

}

std::vector<Detection> read_detections(std::span<const float> output, const Letterbox& letterbox,
                                       const DetectionConfig& config) {
    constexpr int kBoxValues = 4;
    constexpr int kClasses = 80;
    const std::size_t count = output.size() / (kBoxValues + kClasses);

    const auto value = [&](int row, std::size_t i) { return output[row * count + i]; };

    std::vector<Detection> detections;
    for (std::size_t i = 0; i < count; ++i) {
        int best = 0;
        for (int id = 1; id < kClasses; ++id) {
            if (value(kBoxValues + id, i) > value(kBoxValues + best, i)) {
                best = id;
            }
        }

        const float confidence = value(kBoxValues + best, i);
        const bool wanted = std::ranges::find(config.classes, best) != config.classes.end();
        if (confidence <= config.confidence_threshold || !wanted) {
            continue;
        }

        const float width = value(2, i);
        const float height = value(3, i);
        const float x = value(0, i) - width / 2 - letterbox.left;
        const float y = value(1, i) - height / 2 - letterbox.top;
        const float scale = letterbox.scale;

        detections.push_back(
            {{x / scale, y / scale, width / scale, height / scale}, best, confidence});
    }

    return detections;
}

std::vector<Detection> nms(std::vector<Detection> detections, float iou_threshold) {
    std::ranges::stable_sort(detections, std::ranges::greater{}, &Detection::confidence);

    std::vector<Detection> kept;
    for (const auto& detection : detections) {
        const bool repeated = std::ranges::any_of(kept, [&](const Detection& other) {
            return iou(detection.box, other.box) > iou_threshold;
        });
        if (!repeated) {
            kept.push_back(detection);
        }
    }

    return kept;
}

void clip(std::vector<Detection>& detections, cv::Size image) {
    const cv::Rect2f limits(0.0F, 0.0F, static_cast<float>(image.width),
                            static_cast<float>(image.height));
    for (auto& detection : detections) {
        detection.box &= limits;
    }
}

std::string_view vehicle_type(int class_id) {
    switch (class_id) {
        case 2:
            return "car";
        case 3:
            return "motorcycle";
        case 5:
            return "bus";
        case 7:
            return "truck";
        default:
            return "other";
    }
}

}
