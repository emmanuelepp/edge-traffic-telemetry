#include <unistd.h>

#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <ctime>
#include <exception>
#include <iomanip>
#include <iostream>
#include <opencv2/core/utils/logger.hpp>
#include <optional>
#include <sstream>
#include <string>

#include "traffic/capture.hpp"
#include "traffic/color.hpp"
#include "traffic/config.hpp"
#include "traffic/counter.hpp"
#include "traffic/detector.hpp"
#include "traffic/publisher.hpp"
#include "traffic/report.hpp"
#include "traffic/tracker.hpp"

namespace {

constexpr int kFramesPerScreenStatus = 20;
constexpr int kFramesPerLogStatus = 1200;
constexpr const char* kOutbox = "output/outbox";

std::string format_time(std::chrono::system_clock::time_point time, bool is_live) {
    const std::time_t seconds = std::chrono::system_clock::to_time_t(time);
    std::tm parts{};
    is_live ? localtime_r(&seconds, &parts) : gmtime_r(&seconds, &parts);
    std::ostringstream text;
    text << std::put_time(&parts, "%H:%M:%S");
    return text.str();
}

std::string format_status(double milliseconds, int vehicles, std::size_t unsent) {
    std::ostringstream text;
    text << std::fixed << std::setprecision(1) << milliseconds << " ms per frame  " << vehicles
         << " vehicles  " << traffic::Capture::broken_images() << " broken images";
    if (unsent > 0) {
        text << "  " << unsent << " unsent";
    }
    return text.str();
}

}

int main(int argc, char** argv) {
    const char* path = argc > 1 ? argv[1] : "configs/config.yaml";
    cv::utils::logging::setLogLevel(cv::utils::logging::LOG_LEVEL_ERROR);
    try {
        const traffic::Config config = traffic::load_config(path);

        std::cout << "source: " << (config.source.is_live() ? "live stream" : "video file") << '\n'
                  << "engine: " << config.detection.engine << '\n'
                  << "zone: "
                  << (config.detection.zone.empty()
                          ? "whole image"
                          : std::to_string(config.detection.zone.size()) + " corners")
                  << std::endl;

        traffic::Detector detector(config.detection);
        traffic::Tracker tracker(config.tracking);
        traffic::LightMeter light_meter;
        traffic::Counter counter(config.counting, config.tracking.max_lost_seconds, config.road,
                                 config.color);
        const bool is_live = config.source.is_live();
        const bool is_terminal = isatty(STDOUT_FILENO) == 1;
        const int frames_per_status = is_terminal ? kFramesPerScreenStatus : kFramesPerLogStatus;
        traffic::Report report(std::cout, is_terminal);
        const auto note = [&report](const std::string& text) {
            report.note(text, format_time(std::chrono::system_clock::now(), true));
        };
        std::optional<traffic::Publisher> publisher;
        if (config.mqtt && is_live) {
            publisher.emplace(*config.mqtt, kOutbox, note);
        }
        traffic::Capture capture(config.source, note);
        double total_ms = 0.0;
        int measured_frames = 0;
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
            total_ms += elapsed.count();
            ++measured_frames;

            const auto video_start = is_live ? frame->arrival - frame->timestamp
                                             : std::chrono::system_clock::time_point{};
            for (const auto& passage : passages) {
                const auto time = video_start + passage.time;
                report.add(passage, format_time(time, is_live));
                if (publisher) {
                    publisher->send(passage, time);
                }
            }
            if (measured_frames == frames_per_status) {
                report.status(format_status(total_ms / measured_frames, counter.total(),
                                            publisher ? publisher->unsent() : 0));
                total_ms = 0.0;
                measured_frames = 0;
            }
        }
        for (const auto& passage : counter.finish()) {
            report.add(passage,
                       format_time(std::chrono::system_clock::time_point{passage.time}, false));
        }
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
