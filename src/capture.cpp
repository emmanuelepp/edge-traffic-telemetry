#include "traffic/capture.hpp"

#include <chrono>
#include <opencv2/videoio.hpp>
#include <optional>
#include <stdexcept>

namespace traffic {

Capture::Capture(const std::string& uri) {
    source_.open(uri, cv::CAP_FFMPEG);
    if (!source_.isOpened()) {
        throw std::runtime_error("Cannot open the video source");
    }
}

std::optional<Frame> Capture::next() {
    Frame frame;
    while (source_.read(frame.image)) {
        const double ms = source_.get(cv::CAP_PROP_POS_MSEC);
        frame.timestamp = std::chrono::microseconds(static_cast<std::int64_t>(ms * 1000));
        // Skip frames without a valid time
        if (next_index_ > 0 && frame.timestamp <= last_timestamp_) {
            continue;
        }
        last_timestamp_ = frame.timestamp;
        frame.index = next_index_++;
        return frame;
    }
    return std::nullopt;
}

}  // namespace traffic
