#include "traffic/tracker.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <utility>

namespace traffic {

namespace {

constexpr float kMaxSpeed = 1500.0F;
constexpr float kMaxVerticalSpeed = 150.0F;
constexpr float kAcceleration = 700.0F;
constexpr float kVerticalAcceleration = 60.0F;
constexpr float kMaxShared = 0.7F;
constexpr float kShrinkGain = 0.1F;
constexpr float kMaxUnclearSeconds = 2.0F;

struct Pair {
    std::size_t vehicle;
    std::size_t detection;
    float distance;
};

cv::Point2f center(const cv::Rect2f& box) { return (box.tl() + box.br()) / 2.0F; }

float resize(float current, float measured, float confidence) {
    const float gain = measured > current ? confidence : confidence * kShrinkGain;
    return current + (measured - current) * gain;
}

bool shares_most_of(const cv::Rect2f& first_box, const cv::Rect2f& second_box) {
    return (first_box & second_box).area() >
           kMaxShared * std::min(first_box.area(), second_box.area());
}

float seconds_between(std::chrono::microseconds start, std::chrono::microseconds end) {
    return std::chrono::duration<float>(end - start).count();
}

cv::Size2f noise(const cv::Rect2f& box, float confidence, const cv::Size2f& expected) {
    const float share = 0.05F + 0.3F * (1.0F - confidence);
    return {std::hypot(box.width * share, (box.width - expected.width) / 2.0F),
            std::hypot(box.height * share, (box.height - expected.height) / 2.0F)};
}

}

Motion::Motion(float position, float position_noise, float velocity_noise, float acceleration)
    : position_(position),
      position_variance_(position_noise * position_noise),
      velocity_variance_(velocity_noise * velocity_noise),
      acceleration_variance_(acceleration * acceleration) {}

void Motion::predict(float seconds) {
    const float squared = seconds * seconds;
    position_ += velocity_ * seconds;
    position_variance_ += 2.0F * covariance_ * seconds + velocity_variance_ * squared +
                          acceleration_variance_ * squared * squared / 4.0F;
    covariance_ += velocity_variance_ * seconds + acceleration_variance_ * squared * seconds / 2.0F;
    velocity_variance_ += acceleration_variance_ * squared;
}

void Motion::correct(float measured, float noise) {
    const float total = position_variance_ + noise * noise;
    const float position_gain = position_variance_ / total;
    const float velocity_gain = covariance_ / total;
    const float error = measured - position_;

    position_ += position_gain * error;
    velocity_ += velocity_gain * error;
    velocity_variance_ -= velocity_gain * covariance_;
    covariance_ -= position_gain * covariance_;
    position_variance_ -= position_gain * position_variance_;
}

float Motion::distance(float measured, float noise) const {
    return (measured - position_) / std::sqrt(position_variance_ + noise * noise);
}

cv::Rect2f Tracker::Vehicle::expected_box() const {
    return {x.position() - size.width / 2.0F, y.position() - size.height / 2.0F, size.width,
            size.height};
}

Tracker::Tracker(const TrackingConfig& config) : config_(config) {}

std::vector<Track> Tracker::update(const std::vector<Detection>& detections, cv::Size image,
                                   std::chrono::microseconds time) {
    image_ = {{0.0F, 0.0F}, cv::Size2f(image)};
    const float elapsed = seconds_between(time_, time);
    time_ = time;
    std::erase_if(vehicles_, [this](const Vehicle& vehicle) { return is_lost(vehicle); });
    for (auto& vehicle : vehicles_) {
        vehicle.x.predict(elapsed);
        vehicle.y.predict(elapsed);
    }

    std::vector<bool> used(detections.size(), false);
    match(detections, used, config_.start_confidence);
    match(detections, used, 0.0F);

    for (std::size_t index = 0; index < detections.size(); ++index) {
        const auto& detection = detections[index];
        if (!used[index] && detection.confidence >= config_.start_confidence &&
            !is_part_of_a_vehicle(detection.box)) {
            start(detection);
        }
    }

    merge_duplicates();

    std::vector<Track> visible;
    for (const auto& vehicle : vehicles_) {
        if (vehicle.track.last_seen == time_) {
            visible.push_back(vehicle.track);
        }
    }
    return visible;
}

bool Tracker::is_lost(const Vehicle& vehicle) const {
    return seconds_between(vehicle.track.last_seen, time_) > config_.max_lost_seconds ||
           seconds_between(vehicle.last_clear, time_) > kMaxUnclearSeconds;
}

void Tracker::match(const std::vector<Detection>& detections, std::vector<bool>& used,
                    float min_confidence) {
    std::vector<Pair> pairs;
    for (std::size_t vehicle = 0; vehicle < vehicles_.size(); ++vehicle) {
        if (vehicles_[vehicle].track.last_seen == time_) {
            continue;
        }
        for (std::size_t detection = 0; detection < detections.size(); ++detection) {
            if (used[detection] || detections[detection].confidence < min_confidence) {
                continue;
            }
            const bool is_weak = detections[detection].confidence < config_.start_confidence;
            if (is_weak && is_part_of_a_vehicle(detections[detection].box)) {
                continue;
            }
            const auto& candidate = vehicles_[vehicle];
            const cv::Rect2f box = whole_box(candidate, detections[detection]);
            const auto [x_noise, y_noise] =
                noise(box, detections[detection].confidence, candidate.size);
            const float distance = std::hypot(candidate.x.distance(center(box).x, x_noise),
                                              candidate.y.distance(center(box).y, y_noise));
            if (distance <= config_.max_distance) {
                pairs.push_back({vehicle, detection, distance});
            }
        }
    }

    std::ranges::sort(pairs, {}, &Pair::distance);
    for (const auto& [vehicle, detection, distance] : pairs) {
        if (vehicles_[vehicle].track.last_seen != time_ && !used[detection]) {
            follow(vehicles_[vehicle], detections[detection]);
            used[detection] = true;
        }
    }
}

cv::Rect2f Tracker::whole_box(const Vehicle& vehicle, const Detection& detection) const {
    cv::Rect2f box = detection.box;
    if (box.br().x >= image_.br().x - 1.0F) {
        box.width = std::max(box.width, vehicle.size.width);
    }
    return box;
}

void Tracker::follow(Vehicle& vehicle, const Detection& detection) {
    const cv::Rect2f box = whole_box(vehicle, detection);
    const auto [x_noise, y_noise] = noise(box, detection.confidence, vehicle.size);
    vehicle.x.correct(center(box).x, x_noise);
    vehicle.y.correct(center(box).y, y_noise);
    vehicle.size.width = resize(vehicle.size.width, box.width, detection.confidence);
    vehicle.size.height = resize(vehicle.size.height, box.height, detection.confidence);
    vehicle.track.box = detection.box;
    vehicle.track.class_id = detection.class_id;
    vehicle.track.confidence = detection.confidence;
    vehicle.track.last_seen = time_;
    if (detection.confidence >= config_.start_confidence) {
        vehicle.last_clear = time_;
    }
}

void Tracker::start(const Detection& detection) {
    const auto [x, y] = center(detection.box);
    const auto [x_noise, y_noise] =
        noise(detection.box, detection.confidence, detection.box.size());
    vehicles_.push_back(
        {{next_id_++, detection.box, detection.class_id, detection.confidence, time_, time_, {}},
         Motion(x, x_noise, kMaxSpeed, kAcceleration),
         Motion(y, y_noise, kMaxVerticalSpeed, kVerticalAcceleration),
         detection.box.size(),
         time_});
}

void Tracker::merge_duplicates() {
    for (auto older = vehicles_.begin(); older != vehicles_.end(); ++older) {
        for (auto newer = std::next(older); newer != vehicles_.end();) {
            if (!shares_most_of(older->expected_box(), newer->expected_box())) {
                ++newer;
                continue;
            }
            const bool newer_is_better = newer->track.last_seen > older->track.last_seen ||
                                         (newer->track.last_seen == older->track.last_seen &&
                                          newer->track.box.area() > older->track.box.area());
            auto joined_ids = older->track.joined_ids;
            joined_ids.push_back(newer->track.id);
            joined_ids.insert(joined_ids.end(), newer->track.joined_ids.begin(),
                              newer->track.joined_ids.end());
            if (newer_is_better) {
                newer->track.id = older->track.id;
                newer->track.first_seen = older->track.first_seen;
                *older = *newer;
            }
            older->track.joined_ids = std::move(joined_ids);
            newer = vehicles_.erase(newer);
        }
    }
}

bool Tracker::is_part_of_a_vehicle(const cv::Rect2f& box) const {
    return std::ranges::any_of(vehicles_, [&](const Vehicle& vehicle) {
        return vehicle.track.last_seen == time_ && (shares_most_of(box, vehicle.track.box) ||
                                                    shares_most_of(box, vehicle.expected_box()));
    });
}

}
