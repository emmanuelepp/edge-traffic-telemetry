#include "traffic/capture.hpp"

#include <chrono>
#include <iostream>
#include <opencv2/videoio.hpp>
#include <optional>
#include <stdexcept>
#include <thread>

#include "traffic/config.hpp"

namespace traffic {

Capture::Capture(const std::string& uri) : uri_(uri), live_(SourceConfig{uri}.is_live()) {
    if (!open()) {
        throw std::runtime_error("Cannot open the video source");
    }
    start_ = std::chrono::steady_clock::now();
}

bool Capture::open() {
    return source_.open(
        uri_, cv::CAP_FFMPEG,
        {cv::CAP_PROP_OPEN_TIMEOUT_MSEC, 5000, cv::CAP_PROP_READ_TIMEOUT_MSEC, 5000});
}

void Capture::reconnect() {
    std::cerr << "camera lost, reconnecting\n";
    while (!open()) {
        std::this_thread::sleep_for(std::chrono::seconds(2));
    }
    // The camera clock starts again at 0
    offset_ = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - start_);
    std::cerr << "camera back\n";
}

std::optional<Frame> Capture::next() {
    Frame frame;
    while (true) {
        if (!source_.read(frame.image)) {
            if (!live_) {
                return std::nullopt;
            }
            reconnect();
            continue;
        }
        const double ms = source_.get(cv::CAP_PROP_POS_MSEC);
        frame.timestamp = offset_ + std::chrono::microseconds(static_cast<std::int64_t>(ms * 1000));
        // Skip frames without a valid time
        if (next_index_ > 0 && frame.timestamp <= last_timestamp_) {
            continue;
        }
        last_timestamp_ = frame.timestamp;
        frame.index = next_index_++;
        return frame;
    }
}

}