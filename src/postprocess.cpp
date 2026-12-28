#include "traffic/postprocess.hpp"

#include <algorithm>
#include <cstddef>

namespace traffic {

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

}