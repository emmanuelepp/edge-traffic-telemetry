#include <chrono>
#include <cstdlib>
#include <exception>
#include <iomanip>
#include <iostream>
#include <string>

#include "traffic/capture.hpp"
#include "traffic/config.hpp"
#include "traffic/detector.hpp"
#include "traffic/tracker.hpp"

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
        traffic::Capture capture(config.source.uri);
        while (const auto frame = capture.next()) {
            const auto start = std::chrono::steady_clock::now();
            const auto tracks = tracker.update(detector.detect(frame->image), frame->image.size(),
                                               frame->timestamp);
            const std::chrono::duration<double, std::milli> elapsed =
                std::chrono::steady_clock::now() - start;

            if (frame->index % 20 == 0) {
                std::cout << "frame " << frame->index << "  " << frame->timestamp.count() / 1000
                          << " ms  detected in " << elapsed.count() << " ms ";
                for (const auto& track : tracks) {
                    std::cout << "  #" << track.id << ' ' << traffic::vehicle_type(track.class_id)
                              << ' ' << track.confidence;
                }
                std::cout << '\n';
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
