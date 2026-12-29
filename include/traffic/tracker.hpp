#pragma once

#include <chrono>
#include <opencv2/core.hpp>
#include <optional>
#include <vector>

#include "traffic/config.hpp"
#include "traffic/postprocess.hpp"

namespace traffic {

struct Track {
    int id = 0;
    cv::Rect2f box;
    int class_id = 0;
    float confidence = 0.0F;
    std::chrono::microseconds first_seen{0};
    std::chrono::microseconds last_seen{0};
    std::vector<int> joined_ids;
    std::optional<cv::Vec3f> light = std::nullopt;
};

class Motion {
public:
    Motion(float position, float position_noise, float velocity_noise, float acceleration);

    void predict(float seconds);
    void correct(float measured, float noise);

    [[nodiscard]] float distance(float measured, float noise) const;
    [[nodiscard]] float position() const { return position_; }

private:
    float position_;
    float velocity_ = 0.0F;
    float position_variance_;
    float covariance_ = 0.0F;
    float velocity_variance_;
    float acceleration_variance_;
};

class Tracker {
public:
    explicit Tracker(const TrackingConfig& config);

    [[nodiscard]] std::vector<Track> update(const std::vector<Detection>& detections,
                                            cv::Size image, std::chrono::microseconds time);

private:
    struct Vehicle {
        Track track;
        Motion x;
        Motion y;
        cv::Size2f size;
        std::chrono::microseconds last_clear{0};

        [[nodiscard]] cv::Rect2f expected_box() const;
    };

    [[nodiscard]] bool is_lost(const Vehicle& vehicle) const;
    void match(const std::vector<Detection>& detections, std::vector<bool>& used,
               float min_confidence);
    [[nodiscard]] cv::Rect2f whole_box(const Vehicle& vehicle, const Detection& detection) const;
    void follow(Vehicle& vehicle, const Detection& detection);
    void start(const Detection& detection);
    void merge_duplicates();
    [[nodiscard]] bool is_part_of_a_vehicle(const cv::Rect2f& box) const;

    TrackingConfig config_;
    std::vector<Vehicle> vehicles_;
    cv::Rect2f image_;
    std::chrono::microseconds time_{0};
    int next_id_ = 1;
};

}
