#pragma once

#include <filesystem>
#include <opencv2/core.hpp>
#include <string>
#include <vector>

namespace traffic {

struct SourceConfig {
    std::string uri;  // video file or rtsp:// URL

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
    OutputConfig output;
};

// Throws std::runtime_error if a key is missing or invalid
[[nodiscard]] Config load_config(const std::filesystem::path& path);

}  // namespace traffic
