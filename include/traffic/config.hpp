#pragma once

#include <array>
#include <filesystem>
#include <opencv2/core.hpp>
#include <optional>
#include <string>
#include <vector>

namespace traffic {

struct SourceConfig {
    std::string uri;  // video file or rtsp:// URL
    std::optional<double> fps = std::nullopt;

    [[nodiscard]] bool is_live() const;
};

struct DetectionConfig {
    std::string model;
    std::string engine;
    int imgsz = 640;
    float confidence_threshold = 0.5F;
    float iou_threshold = 0.7F;
    std::vector<int> classes;  // COCO class ids
    std::vector<cv::Point2f> zone;
};

struct TrackingConfig {
    float start_confidence = 0.5F;
    float max_distance = 3.0F;
    float max_lost_seconds = 1.5F;
};

struct CountingConfig {
    float line = 0.5F;
};

struct RoadConfig {
    double focal = 1.0;
    cv::Point2f center{0.5F, 0.5F};
    std::array<double, 2> distortion{};
    cv::Matx33d homography = cv::Matx33d::eye();
};

struct ColorConfig {
    float black = 0.0F;
    float white = 0.0F;
};

struct MqttConfig {
    std::string host;
    int port = 1883;
    std::string user;
    std::string password;
};

struct OutputConfig {
    bool save_frames = false;
    std::string frames_dir;
    int frame_interval = 30;
};

struct Config {
    SourceConfig source;
    DetectionConfig detection;
    TrackingConfig tracking;
    CountingConfig counting;
    std::optional<RoadConfig> road;
    std::optional<ColorConfig> color;
    std::optional<MqttConfig> mqtt;
    OutputConfig output;
};

// Throws std::runtime_error if a key is missing or invalid
[[nodiscard]] Config load_config(const std::filesystem::path& path);

}  // namespace traffic
