#include "traffic/config.hpp"

#include <yaml-cpp/yaml.h>

#include <stdexcept>

namespace traffic {
namespace {

template <typename T>
T require(const YAML::Node& root, const std::string& section, const std::string& key) {
    const std::string name = section + "." + key;
    const YAML::Node parent = root[section];
    if (!parent || !parent.IsMap() || !parent[key]) {
        throw std::runtime_error("missing key '" + name + "'");
    }
    try {
        return parent[key].as<T>();
    } catch (const YAML::Exception&) {
        throw std::runtime_error("invalid value for '" + name + "'");
    }
}

void check(bool ok, const std::string& message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

Config parse(const YAML::Node& root) {
    check(root.IsMap(), "expected a YAML map at the top level");

    Config config;
    config.source.uri = require<std::string>(root, "source", "uri");
    check(!config.source.uri.empty(), "'source.uri' is empty");

    auto& detection = config.detection;
    detection.model = require<std::string>(root, "detection", "model");
    detection.engine = require<std::string>(root, "detection", "engine");
    detection.imgsz = require<int>(root, "detection", "imgsz");
    detection.confidence_threshold = require<float>(root, "detection", "confidence_threshold");
    detection.iou_threshold = require<float>(root, "detection", "iou_threshold");
    detection.classes = require<std::vector<int>>(root, "detection", "classes");
    check(detection.imgsz > 0 && detection.imgsz % 32 == 0,
          "'detection.imgsz' must be a positive multiple of 32");
    check(detection.confidence_threshold >= 0.0F && detection.confidence_threshold <= 1.0F,
          "'detection.confidence_threshold' must be between 0 and 1");
    check(detection.iou_threshold >= 0.0F && detection.iou_threshold <= 1.0F,
          "'detection.iou_threshold' must be between 0 and 1");

    auto& output = config.output;
    output.save_frames = require<bool>(root, "output", "save_frames");
    output.frames_dir = require<std::string>(root, "output", "frames_dir");
    output.frame_interval = require<int>(root, "output", "frame_interval");
    check(output.frame_interval > 0, "'output.frame_interval' must be positive");

    return config;
}

}  // namespace

bool SourceConfig::is_live() const {
    return uri.starts_with("rtsp://") || uri.starts_with("rtsps://");
}

Config load_config(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) {
        throw std::runtime_error("config not found at '" +
                                 std::filesystem::absolute(path).string() + "'");
    }
    try {
        return parse(YAML::LoadFile(path.string()));
    } catch (const std::exception& error) {
        throw std::runtime_error(path.string() + ": " + error.what());
    }
}

}  // namespace traffic
