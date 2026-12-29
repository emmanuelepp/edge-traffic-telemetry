#include <chrono>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <exception>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "traffic/capture.hpp"
#include "traffic/color.hpp"
#include "traffic/config.hpp"
#include "traffic/counter.hpp"
#include "traffic/detector.hpp"
#include "traffic/tracker.hpp"

namespace {

constexpr int kFramesPerStatus = 1200;
constexpr float kMilesPerHour = 2.23694F;

std::string format_time(std::time_t seconds, bool is_live) {
    std::tm parts{};
    is_live ? localtime_r(&seconds, &parts) : gmtime_r(&seconds, &parts);
    std::ostringstream text;
    text << std::put_time(&parts, "%H:%M:%S");
    return text.str();
}

void print(const std::vector<traffic::Passage>& passages, std::chrono::microseconds video_time,
           bool is_live) {
    const auto start = is_live ? std::chrono::system_clock::now() - video_time
                               : std::chrono::system_clock::time_point{};
    for (const auto& passage : passages) {
        const auto seconds = std::chrono::system_clock::to_time_t(start + passage.time);
        std::cout << "vehicle " << passage.number << "  " << traffic::vehicle_type(passage.class_id)
                  << "  " << (passage.color ? traffic::color_name(*passage.color) : "no color")
                  << "  ";
        if (passage.speed) {
            std::cout << std::lround(*passage.speed * kMilesPerHour) << " mph";
        } else {
            std::cout << "no speed";
        }
        std::cout << "  " << format_time(seconds, is_live) << std::endl;
    }
}

}

int main(int argc, char** argv) {
    const char* path = argc > 1 ? argv[1] : "configs/config.yaml";
    try {
        const traffic::Config config = traffic::load_config(path);

        std::cout << "source: " << (config.source.is_live() ? "live stream" : "video file") << '\n'
                  << "engine: " << config.detection.engine << '\n'
                  << "zone: "
                  << (config.detection.zone.empty()
                          ? "whole image"
                          : std::to_string(config.detection.zone.size()) + " corners")
                  << '\n'
                  << std::fixed << std::setprecision(2);

        traffic::Detector detector(config.detection);
        traffic::Tracker tracker(config.tracking);
        traffic::LightMeter light_meter;
        traffic::Counter counter(config.counting, config.tracking.max_lost_seconds, config.road,
                                 config.color);
        traffic::Capture capture(config.source.uri);
        while (const auto frame = capture.next()) {
            const auto start = std::chrono::steady_clock::now();
            auto tracks = tracker.update(detector.detect(frame->image), frame->image.size(),
                                         frame->timestamp);
            if (config.color) {
                light_meter.measure(frame->image, frame->timestamp, tracks);
            }
            const auto passages = counter.update(tracks, frame->image.size(), frame->timestamp);
            const std::chrono::duration<double, std::milli> elapsed =
                std::chrono::steady_clock::now() - start;

            print(passages, frame->timestamp, config.source.is_live());
            if (frame->index % kFramesPerStatus == 0) {
                std::cout << "frame " << frame->index << "  " << elapsed.count() << " ms  "
                          << counter.total() << " vehicles  " << traffic::Capture::broken_images()
                          << " broken images" << std::endl;
            }
        }
        print(counter.finish(), {}, false);
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
