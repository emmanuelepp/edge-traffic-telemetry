#pragma once

#include <chrono>
#include <map>
#include <opencv2/core.hpp>
#include <optional>
#include <vector>

#include "traffic/color.hpp"
#include "traffic/config.hpp"
#include "traffic/road.hpp"
#include "traffic/tracker.hpp"

namespace traffic {

struct Passage {
    int number = 0;
    int class_id = 0;
    std::chrono::microseconds time{0};
    std::optional<float> speed;
    std::optional<Color> color;
};

class Counter {
public:
    Counter(const CountingConfig& config, float max_lost_seconds,
            const std::optional<RoadConfig>& road = std::nullopt,
            const std::optional<ColorConfig>& color = std::nullopt);

    [[nodiscard]] std::vector<Passage> update(const std::vector<Track>& tracks, cv::Size image,
                                              std::chrono::microseconds time);
    [[nodiscard]] std::vector<Passage> finish();
    [[nodiscard]] int total() const { return total_; }

private:
    struct Vehicle {
        std::map<int, float> votes;
        std::vector<Place> places;
        std::vector<Light> lights;
        bool before_line = false;
        std::optional<std::chrono::microseconds> crossed_at;
        bool reported = false;
        std::chrono::microseconds last_seen{0};
    };

    [[nodiscard]] static bool crossed_apart(const Vehicle& first, const Vehicle& second);

    void follow(const Track& track, cv::Size image);
    void join(Vehicle& vehicle, const std::vector<int>& joined_ids);
    [[nodiscard]] std::vector<Passage> report(std::chrono::microseconds time);

    CountingConfig config_;
    std::chrono::microseconds max_lost_;
    std::optional<Road> road_;
    std::optional<ColorConfig> color_;
    std::map<int, Vehicle> vehicles_;
    int total_ = 0;
};

}
