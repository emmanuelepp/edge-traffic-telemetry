#pragma once

#include <chrono>
#include <opencv2/core.hpp>
#include <optional>
#include <string>
#include <vector>

#include "traffic/config.hpp"
#include "traffic/tracker.hpp"

namespace traffic {

enum class Color { kBlack, kGray, kWhite, kRed, kBlue };

struct Light {
    std::chrono::microseconds time{0};
    cv::Vec3f bgr;
    float confidence = 0.0F;
};

class LightMeter {
public:
    void measure(const cv::Mat& image, std::chrono::microseconds time, std::vector<Track>& tracks);

private:
    void learn_haze(const cv::Mat& image, std::chrono::microseconds time,
                    const std::vector<Track>& tracks);
    [[nodiscard]] std::optional<cv::Vec3f> light_of(const cv::Mat& image,
                                                    const cv::Rect2f& box) const;

    cv::Mat haze_;
    std::optional<std::chrono::microseconds> learned_at_;
};

[[nodiscard]] std::optional<Color> choose_color(const std::vector<Light>& lights,
                                                const ColorConfig& config);
[[nodiscard]] std::string color_name(Color color);

}
