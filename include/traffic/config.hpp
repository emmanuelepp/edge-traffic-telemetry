#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace traffic {

struct SourceConfig {
    std::string uri;  // video file path or rtsp:// URL

    [[nodiscard]] bool is_live() const;
};

struct DetectionConfig {
    std::string model;
    int imgsz = 640;
    float confidence_threshold = 0.5F;
    std::vector<int> classes;  // COCO class ids
};

struct OutputConfig {
    bool save_frames = false;
    std::string frames_dir;
    int frame_interval = 30;
};

struct Config {
    SourceConfig source;
    DetectionConfig detection;
    OutputConfig output;
};

// Throws std::runtime_error, naming the file and the key, if anything is missing or invalid.
[[nodiscard]] Config load_config(const std::filesystem::path& path);

}  // namespace traffic
