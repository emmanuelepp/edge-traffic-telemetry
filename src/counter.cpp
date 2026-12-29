#include "traffic/counter.hpp"

#include <chrono>

namespace traffic {

namespace {

constexpr int kCar = 2;
constexpr float kMinOtherShare = 0.3F;
constexpr std::chrono::milliseconds kSameCrossing{500};
constexpr std::chrono::seconds kMaxWait{5};
constexpr std::chrono::seconds kWindow{3};

int most_voted(const std::map<int, float>& votes) {
    float total = 0.0F;
    float other_total = 0.0F;
    float other_best = 0.0F;
    int other_class = kCar;
    for (const auto& [class_id, weight] : votes) {
        total += weight;
        if (class_id == kCar) {
            continue;
        }
        other_total += weight;
        if (weight > other_best) {
            other_best = weight;
            other_class = class_id;
        }
    }
    return other_total > kMinOtherShare * total ? other_class : kCar;
}

}

Counter::Counter(const CountingConfig& config, float max_lost_seconds,
                 const std::optional<RoadConfig>& road, const std::optional<ColorConfig>& color)
    : config_(config),
      max_lost_(std::chrono::duration_cast<std::chrono::microseconds>(
          std::chrono::duration<float>(max_lost_seconds))),
      color_(color) {
    if (road) {
        road_.emplace(*road);
    }
}

std::vector<Passage> Counter::update(const std::vector<Track>& tracks, cv::Size image,
                                     std::chrono::microseconds time) {
    for (const auto& track : tracks) {
        follow(track, image);
    }
    return report(time);
}

std::vector<Passage> Counter::finish() { return report(std::chrono::microseconds::max()); }

void Counter::follow(const Track& track, cv::Size image) {
    auto& vehicle = vehicles_[track.id];
    join(vehicle, track.joined_ids);
    vehicle.last_seen = track.last_seen;
    if (vehicle.crossed_at) {
        return;
    }
    vehicle.votes[track.class_id] += track.confidence;
    const auto is_old = [&](const auto& sample) {
        return sample.time <= track.last_seen - kWindow;
    };
    std::erase_if(vehicle.places, is_old);
    std::erase_if(vehicle.lights, is_old);
    if (road_) {
        if (const auto position = road_->locate(track.box, image)) {
            vehicle.places.push_back({track.last_seen, *position, track.confidence});
        }
    }
    if (track.light) {
        vehicle.lights.push_back({track.last_seen, *track.light, track.confidence});
    }
    const float line = config_.line * static_cast<float>(image.width);
    const bool is_before_line = track.box.x + track.box.width / 2.0F < line;
    if (vehicle.before_line && !is_before_line) {
        vehicle.crossed_at = track.last_seen;
    }
    vehicle.before_line = is_before_line;
}

bool Counter::crossed_apart(const Vehicle& first, const Vehicle& second) {
    return first.crossed_at && second.crossed_at &&
           std::chrono::abs(*first.crossed_at - *second.crossed_at) > kSameCrossing;
}

void Counter::join(Vehicle& vehicle, const std::vector<int>& joined_ids) {
    for (const int id : joined_ids) {
        const auto joined = vehicles_.find(id);
        if (joined == vehicles_.end() || crossed_apart(vehicle, joined->second)) {
            continue;
        }
        for (const auto& [class_id, weight] : joined->second.votes) {
            vehicle.votes[class_id] += weight;
        }
        vehicle.places.insert(vehicle.places.end(), joined->second.places.begin(),
                              joined->second.places.end());
        vehicle.lights.insert(vehicle.lights.end(), joined->second.lights.begin(),
                              joined->second.lights.end());
        vehicle.before_line |= joined->second.before_line;
        vehicle.reported |= joined->second.reported;
        if (!vehicle.crossed_at) {
            vehicle.crossed_at = joined->second.crossed_at;
        }
        vehicles_.erase(joined);
    }
}

std::vector<Passage> Counter::report(std::chrono::microseconds time) {
    std::vector<Passage> passages;
    std::erase_if(vehicles_, [&](auto& entry) {
        auto& vehicle = entry.second;
        const bool is_gone = time - vehicle.last_seen > max_lost_;
        if (vehicle.crossed_at && !vehicle.reported &&
            (is_gone || time - *vehicle.crossed_at > kMaxWait)) {
            passages.push_back({++total_, most_voted(vehicle.votes), *vehicle.crossed_at,
                                measure_speed(vehicle.places),
                                color_ ? choose_color(vehicle.lights, *color_) : std::nullopt});
            vehicle.reported = true;
        }
        return is_gone;
    });
    return passages;
}

}
