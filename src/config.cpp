#include "traffic/config.hpp"

#include <yaml-cpp/yaml.h>

#include <algorithm>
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

std::vector<cv::Point2f> read_zone(const YAML::Node& root) {
    if (!root["detection"]["zone"]) {
        return {};
    }
    std::vector<cv::Point2f> zone;
    for (const auto& corner : require<std::vector<std::vector<float>>>(root, "detection", "zone")) {
        check(corner.size() == 2, "each corner of 'detection.zone' must be [x, y]");
        check(corner[0] >= 0.0F && corner[0] <= 1.0F && corner[1] >= 0.0F && corner[1] <= 1.0F,
              "the corners of 'detection.zone' must be between 0 and 1");
        zone.emplace_back(corner[0], corner[1]);
    }
    check(zone.empty() || zone.size() >= 3, "'detection.zone' needs at least 3 corners");
    return zone;
}

std::vector<double> read_numbers(const YAML::Node& root, const std::string& key,
                                 std::size_t count) {
    const auto numbers = require<std::vector<double>>(root, "road", key);
    check(numbers.size() == count,
          "'road." + key + "' needs " + std::to_string(count) + " numbers");
    return numbers;
}

std::optional<RoadConfig> read_road(const YAML::Node& root) {
    if (!root["road"]) {
        return std::nullopt;
    }
    RoadConfig road;
    road.focal = require<double>(root, "road", "focal");
    check(road.focal > 0.0, "'road.focal' must be positive");
    const auto center = read_numbers(root, "center", 2);
    road.center = cv::Point2f(static_cast<float>(center[0]), static_cast<float>(center[1]));
    std::ranges::copy(read_numbers(root, "distortion", 2), road.distortion.begin());
    std::ranges::copy(read_numbers(root, "homography", 9), road.homography.val);
    return road;
}

std::optional<ColorConfig> read_color(const YAML::Node& root) {
    if (!root["color"]) {
        return std::nullopt;
    }
    ColorConfig color;
    color.black = require<float>(root, "color", "black");
    color.white = require<float>(root, "color", "white");
    check(color.black > 0.0F && color.black < color.white && color.white < 100.0F,
          "'color.black' must be lower than 'color.white', both between 0 and 100");
    return color;
}

std::optional<MqttConfig> read_mqtt(const YAML::Node& root) {
    if (!root["mqtt"]) {
        return std::nullopt;
    }
    MqttConfig mqtt;
    mqtt.host = require<std::string>(root, "mqtt", "host");
    mqtt.port = require<int>(root, "mqtt", "port");
    mqtt.user = require<std::string>(root, "mqtt", "user");
    mqtt.password = require<std::string>(root, "mqtt", "password");
    check(!mqtt.host.empty(), "'mqtt.host' is empty");
    check(mqtt.port > 0 && mqtt.port < 65536, "'mqtt.port' must be between 1 and 65535");
    return mqtt;
}

Config parse(const YAML::Node& root) {
    check(root.IsMap(), "expected a YAML map at the top level");

    Config config;
    config.source.uri = require<std::string>(root, "source", "uri");
    check(!config.source.uri.empty(), "'source.uri' is empty");
    if (root["source"]["fps"]) {
        config.source.fps = require<double>(root, "source", "fps");
        check(*config.source.fps >= 1.0 && *config.source.fps <= 240.0,
              "'source.fps' must be between 1 and 240");
    }

    auto& detection = config.detection;
    detection.model = require<std::string>(root, "detection", "model");
    detection.engine = require<std::string>(root, "detection", "engine");
    detection.imgsz = require<int>(root, "detection", "imgsz");
    detection.confidence_threshold = require<float>(root, "detection", "confidence_threshold");
    detection.iou_threshold = require<float>(root, "detection", "iou_threshold");
    detection.classes = require<std::vector<int>>(root, "detection", "classes");
    detection.zone = read_zone(root);
    check(detection.imgsz > 0 && detection.imgsz % 32 == 0,
          "'detection.imgsz' must be a positive multiple of 32");
    check(detection.confidence_threshold >= 0.0F && detection.confidence_threshold <= 1.0F,
          "'detection.confidence_threshold' must be between 0 and 1");
    check(detection.iou_threshold >= 0.0F && detection.iou_threshold <= 1.0F,
          "'detection.iou_threshold' must be between 0 and 1");

    auto& tracking = config.tracking;
    tracking.start_confidence = require<float>(root, "tracking", "start_confidence");
    tracking.max_distance = require<float>(root, "tracking", "max_distance");
    tracking.max_lost_seconds = require<float>(root, "tracking", "max_lost_seconds");
    check(tracking.start_confidence >= detection.confidence_threshold &&
              tracking.start_confidence <= 1.0F,
          "'tracking.start_confidence' must be between 'detection.confidence_threshold' and 1");
    check(tracking.max_distance > 0.0F, "'tracking.max_distance' must be positive");
    check(tracking.max_lost_seconds > 0.0F, "'tracking.max_lost_seconds' must be positive");

    config.counting.line = require<float>(root, "counting", "line");
    check(config.counting.line > 0.0F && config.counting.line < 1.0F,
          "'counting.line' must be between 0 and 1");

    config.road = read_road(root);
    config.color = read_color(root);
    config.mqtt = read_mqtt(root);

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
