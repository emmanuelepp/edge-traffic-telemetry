#pragma once

#include <chrono>
#include <map>
#include <opencv2/core.hpp>
#include <optional>
#include <vector>

#include "traffic/config.hpp"
#include "traffic/tracker.hpp"

namespace traffic {

struct Passage {
    int number = 0;
    int class_id = 0;
    std::chrono::microseconds time{0};
};

class Counter {
public:
    Counter(const CountingConfig& config, float max_lost_seconds);

    [[nodiscard]] std::vector<Passage> update(const std::vector<Track>& tracks, cv::Size image,
                                              std::chrono::microseconds time);
    [[nodiscard]] std::vector<Passage> finish();
    [[nodiscard]] int total() const { return total_; }

private:
    struct Vehicle {
        std::map<int, float> votes;
        bool before_line = false;
        std::optional<std::chrono::microseconds> crossed_at;
        bool reported = false;
        std::chrono::microseconds last_seen{0};
    };

    [[nodiscard]] static bool crossed_apart(const Vehicle& first, const Vehicle& second);

    void follow(const Track& track, float line);
    void join(Vehicle& vehicle, const std::vector<int>& joined_ids);
    [[nodiscard]] std::vector<Passage> report(std::chrono::microseconds time);

    CountingConfig config_;
    std::chrono::microseconds max_lost_;
    std::map<int, Vehicle> vehicles_;
    int total_ = 0;
};

}
