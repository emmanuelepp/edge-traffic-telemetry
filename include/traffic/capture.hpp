#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <opencv2/core.hpp>
#include <opencv2/videoio.hpp>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>

#include "traffic/config.hpp"
#include "traffic/frame_clock.hpp"

namespace traffic {

// Copies share the same pixels, use image.clone() if you need your own
struct Frame {
    cv::Mat image;                           // BGR
    std::chrono::microseconds timestamp{0};  // since the start of the video
    std::int64_t index = 0;
    std::chrono::system_clock::time_point arrival;
};

// Reads frames from a video file or an rtsp:// stream
class Capture {
public:
    // Throws std::runtime_error if it can't open the source
    explicit Capture(SourceConfig config, std::function<void(const std::string&)> notify = {});

    // Empty when the video ends
    [[nodiscard]] std::optional<Frame> next();
    [[nodiscard]] static int broken_images();

private:
    bool open();
    [[nodiscard]] double frame_rate() const;
    void reconnect(const std::stop_token& stop);
    bool fetch();
    [[nodiscard]] std::optional<Frame> read(const std::stop_token& stop);
    void keep_reading(const std::stop_token& stop);

    SourceConfig config_;
    std::function<void(const std::string&)> notify_;
    cv::VideoCapture source_;
    std::int64_t next_index_ = 0;
    FrameClock clock_{0.0};
    std::optional<std::chrono::microseconds> last_camera_time_;
    std::chrono::microseconds offset_{0};
    std::chrono::steady_clock::time_point start_;
    std::deque<Frame> waiting_;
    bool ended_ = false;

    std::mutex mutex_;
    std::condition_variable has_frames_;
    std::deque<Frame> ready_;
    std::jthread reader_;
};
}  // namespace traffic
