#include "traffic/color.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <opencv2/imgproc.hpp>
#include <utility>

namespace traffic {

namespace {

constexpr int kCell = 8;
constexpr float kFullLight = 100.0F;
constexpr float kUnknown = -1.0F;
constexpr float kHazeShare = 0.75F;
constexpr float kHazeSeconds = 600.0F;
constexpr float kMaxStepSeconds = 1.0F;
constexpr std::chrono::milliseconds kLearnInterval{250};
constexpr float kEdgeMargin = 4.0F;
constexpr float kPanelLeft = 0.15F;
constexpr float kPanelRight = 0.85F;
constexpr float kPanelTop = 0.45F;
constexpr float kPanelBottom = 0.75F;
constexpr std::size_t kMinLights = 5;
constexpr float kMinRed = 0.45F;
constexpr float kMinBlue = 0.7F;
constexpr float kMinTintShare = 0.25F;

const cv::Mat& light_table() {
    static const cv::Mat table = [] {
        cv::Mat values(1, 256, CV_32F);
        for (int level = 0; level < 256; ++level) {
            const float share = static_cast<float>(level) / 255.0F;
            values.at<float>(level) =
                kFullLight *
                (share <= 0.04045F ? share / 12.92F : std::pow((share + 0.055F) / 1.055F, 2.4F));
        }
        return values;
    }();
    return table;
}

cv::Size count_cells(const cv::Mat& image) { return {image.cols / kCell, image.rows / kCell}; }

cv::Mat read_light(const cv::Mat& image, const cv::Rect& cells) {
    const cv::Rect pixels(cells.tl() * kCell, cells.size() * kCell);
    cv::Mat small;
    cv::resize(image(pixels), small, cells.size(), 0.0, 0.0, cv::INTER_AREA);
    cv::Mat light;
    cv::LUT(small, light_table(), light);
    return light;
}

int to_cell(float pixel) { return static_cast<int>(pixel) / kCell; }

float weighted_median(std::vector<std::pair<float, float>> values) {
    std::ranges::sort(values);
    float total = 0.0F;
    for (const auto& [value, weight] : values) {
        total += weight;
    }
    float sum = 0.0F;
    for (const auto& [value, weight] : values) {
        sum += weight;
        if (sum >= total / 2.0F) {
            return value;
        }
    }
    return values.back().first;
}

}

void LightMeter::measure(const cv::Mat& image, std::chrono::microseconds time,
                         std::vector<Track>& tracks) {
    if (!learned_at_ || time - *learned_at_ >= kLearnInterval ||
        haze_.size() != count_cells(image)) {
        learn_haze(image, time, tracks);
    }
    for (auto& track : tracks) {
        track.light = light_of(image, track.box);
    }
}

void LightMeter::learn_haze(const cv::Mat& image, std::chrono::microseconds time,
                            const std::vector<Track>& tracks) {
    const cv::Size size = count_cells(image);
    if (haze_.size() != size) {
        haze_ = cv::Mat(size, CV_32FC3, cv::Scalar::all(kUnknown));
    }
    const float elapsed =
        learned_at_ ? std::chrono::duration<float>(time - *learned_at_).count() : 0.0F;
    const float gain = std::min(elapsed, kMaxStepSeconds) / kHazeSeconds;
    learned_at_ = time;

    cv::Mat has_vehicle(size, CV_8U, cv::Scalar(0));
    for (const auto& track : tracks) {
        const cv::Point first(to_cell(track.box.x), to_cell(track.box.y));
        const cv::Point last(to_cell(track.box.br().x), to_cell(track.box.br().y));
        cv::rectangle(has_vehicle, first, last, cv::Scalar(1), cv::FILLED);
    }

    const cv::Mat light = read_light(image, {{0, 0}, size});
    haze_.forEach<cv::Vec3f>([&](cv::Vec3f& haze, const int* cell) {
        const auto& seen = light.at<cv::Vec3f>(cell[0], cell[1]);
        if (haze[0] == kUnknown) {
            if (has_vehicle.at<unsigned char>(cell[0], cell[1]) == 0) {
                haze = seen * kHazeShare;
            }
            return;
        }
        for (int channel = 0; channel < 3; ++channel) {
            const float raised =
                haze[channel] + (seen[channel] * kHazeShare - haze[channel]) * gain;
            haze[channel] = std::min(raised, seen[channel]);
        }
    });
}

std::optional<cv::Vec3f> LightMeter::light_of(const cv::Mat& image, const cv::Rect2f& box) const {
    if (box.x < kEdgeMargin || box.br().x > static_cast<float>(image.cols) - kEdgeMargin) {
        return std::nullopt;
    }
    const int left = to_cell(box.x + box.width * kPanelLeft);
    const int right = to_cell(box.x + box.width * kPanelRight);
    const int top = to_cell(box.y + box.height * kPanelTop);
    const int bottom = to_cell(box.y + box.height * kPanelBottom);
    const cv::Rect panel =
        cv::Rect(left, top, std::max(right - left, 1), std::max(bottom - top, 1)) &
        cv::Rect({0, 0}, haze_.size());
    if (panel.empty()) {
        return std::nullopt;
    }

    const cv::Mat light = read_light(image, panel);
    std::array<std::vector<float>, 3> values;
    for (int row = 0; row < panel.height; ++row) {
        for (int column = 0; column < panel.width; ++column) {
            const auto& haze = haze_.at<cv::Vec3f>(panel.y + row, panel.x + column);
            if (haze[0] == kUnknown) {
                continue;
            }
            const cv::Vec3f own = light.at<cv::Vec3f>(row, column) - haze;
            for (int channel = 0; channel < 3; ++channel) {
                values[static_cast<std::size_t>(channel)].push_back(own[channel]);
            }
        }
    }
    if (values[0].empty()) {
        return std::nullopt;
    }

    cv::Vec3f median;
    for (int channel = 0; channel < 3; ++channel) {
        auto& all = values[static_cast<std::size_t>(channel)];
        const auto middle = all.begin() + static_cast<std::ptrdiff_t>(all.size() / 2);
        std::ranges::nth_element(all, middle);
        median[channel] = *middle;
    }
    return median;
}

std::optional<Color> choose_color(const std::vector<Light>& lights, const ColorConfig& config) {
    if (lights.size() < kMinLights) {
        return std::nullopt;
    }
    std::array<float, 3> bgr{};
    for (int channel = 0; channel < 3; ++channel) {
        std::vector<std::pair<float, float>> values;
        for (const auto& light : lights) {
            values.emplace_back(light.bgr[channel], light.confidence);
        }
        bgr[static_cast<std::size_t>(channel)] = weighted_median(std::move(values));
    }
    const auto [blue, green, red] = bgr;
    const float brightness = (blue + green + red) / 3.0F;
    if (brightness > config.white) {
        return Color::kWhite;
    }
    const float min_tint = kMinTintShare * brightness;
    if (red - std::max(green, blue) > std::max(kMinRed, min_tint)) {
        return Color::kRed;
    }
    if (blue - std::max(green, red) > std::max(kMinBlue, min_tint)) {
        return Color::kBlue;
    }
    return brightness < config.black ? Color::kBlack : Color::kGray;
}

std::string color_name(Color color) {
    switch (color) {
        case Color::kBlack:
            return "black";
        case Color::kGray:
            return "gray";
        case Color::kWhite:
            return "white";
        case Color::kRed:
            return "red";
        case Color::kBlue:
            return "blue";
    }
    return "unknown";
}

}
