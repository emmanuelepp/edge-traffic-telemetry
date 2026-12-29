#include "traffic/road.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>

namespace traffic {

namespace {

constexpr float kEdgeMargin = 3.0F;
constexpr int kLensSteps = 40;
constexpr int kFitSteps = 10;
constexpr float kMaxSideways = 1.0F;
constexpr std::size_t kMinPlaces = 8;
constexpr float kMinDistance = 6.0F;
constexpr double kMinScatter = 0.02;
constexpr float kMinSpeed = 1.0F;
constexpr float kMaxSpeed = 45.0F;
constexpr float kMilesPerHour = 2.23694F;

template <typename T>
T median(std::vector<T> values) {
    const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
    std::ranges::nth_element(values, middle);
    return *middle;
}

double fit_speed(const std::vector<Place>& places) {
    std::vector<double> times;
    std::vector<double> weights;
    for (const auto& place : places) {
        times.push_back(std::chrono::duration<double>(place.time - places.front().time).count());
        weights.push_back(place.confidence);
    }

    double speed = 0.0;
    for (int step = 0; step < kFitSteps; ++step) {
        double total = 0.0;
        double mean_time = 0.0;
        double mean_position = 0.0;
        for (std::size_t index = 0; index < places.size(); ++index) {
            total += weights[index];
            mean_time += weights[index] * times[index];
            mean_position += weights[index] * places[index].position.x;
        }
        mean_time /= total;
        mean_position /= total;

        double together = 0.0;
        double spread = 0.0;
        for (std::size_t index = 0; index < places.size(); ++index) {
            const double time = times[index] - mean_time;
            together += weights[index] * time * (places[index].position.x - mean_position);
            spread += weights[index] * time * time;
        }
        speed = together / spread;

        std::vector<double> errors;
        for (std::size_t index = 0; index < places.size(); ++index) {
            errors.push_back(std::abs(places[index].position.x - mean_position -
                                      speed * (times[index] - mean_time)));
        }
        const double limit = 2.0 * (1.4826 * median(errors) + kMinScatter);
        for (std::size_t index = 0; index < places.size(); ++index) {
            const double error = errors[index] / limit;
            weights[index] = places[index].confidence / (1.0 + error * error);
        }
    }
    return speed;
}

}

Road::Road(const RoadConfig& config) : config_(config) {}

std::optional<cv::Point2f> Road::locate(const cv::Rect2f& box, cv::Size image) const {
    const auto width = static_cast<float>(image.width);
    const auto height = static_cast<float>(image.height);
    if (box.x < kEdgeMargin || box.br().x > width - kEdgeMargin) {
        return std::nullopt;
    }

    const cv::Point2d seen((box.x + box.width / 2.0F - config_.center.x * width) / width,
                           (box.br().y - config_.center.y * height) / width);
    const cv::Point2d distorted = seen / config_.focal;
    cv::Point2d point = distorted;
    for (int step = 0; step < kLensSteps; ++step) {
        const double radius = point.dot(point);
        point = distorted /
                (1.0 + config_.distortion[0] * radius + config_.distortion[1] * radius * radius);
    }

    const cv::Vec3d place = config_.homography * cv::Vec3d(point.x, point.y, 1.0);
    return cv::Point2f(static_cast<float>(place[0] / place[2]),
                       static_cast<float>(place[1] / place[2]));
}

std::optional<float> measure_speed(std::vector<Place> places) {
    if (places.empty()) {
        return std::nullopt;
    }

    std::vector<float> across;
    for (const auto& place : places) {
        across.push_back(place.position.y);
    }
    const float lane = median(across);
    std::erase_if(places, [&](const Place& place) {
        return std::abs(place.position.y - lane) >= kMaxSideways;
    });
    if (places.size() < kMinPlaces) {
        return std::nullopt;
    }

    const auto [first, second] = std::ranges::minmax_element(
        places, {}, [](const Place& place) { return place.position.x; });
    if (second->position.x - first->position.x < kMinDistance) {
        return std::nullopt;
    }
    const auto speed = static_cast<float>(fit_speed(places));
    if (speed < kMinSpeed || speed > kMaxSpeed) {
        return std::nullopt;
    }
    return speed;
}

float to_mph(float meters_per_second) { return meters_per_second * kMilesPerHour; }

}
