#include "traffic/counter.hpp"

#include <chrono>

namespace traffic {

namespace {

constexpr int kCar = 2;
constexpr float kMinOtherShare = 0.3F;
constexpr std::chrono::milliseconds kSameCrossing{500};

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

Counter::Counter(const CountingConfig& config, float max_lost_seconds)
    : config_(config),
      max_lost_(std::chrono::duration_cast<std::chrono::microseconds>(
          std::chrono::duration<float>(max_lost_seconds))) {}

std::vector<Passage> Counter::update(const std::vector<Track>& tracks, cv::Size image,
                                     std::chrono::microseconds time) {
    for (const auto& track : tracks) {
        follow(track, config_.line * static_cast<float>(image.width));
    }
    return take_out(time - max_lost_);
}

std::vector<Passage> Counter::finish() { return take_out(std::chrono::microseconds::max()); }

void Counter::follow(const Track& track, float line) {
    auto& vehicle = vehicles_[track.id];
    join(vehicle, track.joined_ids);
    vehicle.last_seen = track.last_seen;
    if (vehicle.crossed_at) {
        return;
    }
    const bool is_before_line = track.box.x + track.box.width / 2.0F < line;
    vehicle.votes[track.class_id] += track.confidence;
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
        vehicle.before_line |= joined->second.before_line;
        if (!vehicle.crossed_at) {
            vehicle.crossed_at = joined->second.crossed_at;
        }
        vehicles_.erase(joined);
    }
}

std::vector<Passage> Counter::take_out(std::chrono::microseconds last_seen_before) {
    std::vector<Passage> passages;
    std::erase_if(vehicles_, [&](const auto& entry) {
        const auto& vehicle = entry.second;
        if (vehicle.last_seen >= last_seen_before) {
            return false;
        }
        if (vehicle.crossed_at) {
            passages.push_back({++total_, most_voted(vehicle.votes), *vehicle.crossed_at});
        }
        return true;
    });
    return passages;
}

}
