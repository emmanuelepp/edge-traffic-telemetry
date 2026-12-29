#include "traffic/capture.hpp"

#include <dlfcn.h>

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <iostream>
#include <opencv2/videoio.hpp>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <thread>

#include "traffic/config.hpp"

namespace traffic {

namespace {

using MessageHandler = void (*)(void*, int, const char*, std::va_list);

std::atomic<int> broken_image_count{0};

template <typename Function>
Function find_in_ffmpeg(const char* name) {
    return reinterpret_cast<Function>(dlsym(RTLD_DEFAULT, name));
}

std::string_view sender_of(void* context) {
    const auto* sender = context != nullptr ? *static_cast<const char***>(context) : nullptr;
    return sender != nullptr ? *sender : "";
}

void handle_message(void* context, int level, const char* text, std::va_list values) {
    static const auto print = find_in_ffmpeg<MessageHandler>("av_log_default_callback");
    if (sender_of(context) != "AVCodecContext") {
        print(context, level, text, values);
    } else if (std::string_view(text).starts_with("concealing")) {
        ++broken_image_count;
    }
}

void count_broken_images() {
    const auto set_handler = find_in_ffmpeg<void (*)(MessageHandler)>("av_log_set_callback");
    if (set_handler != nullptr) {
        set_handler(handle_message);
    }
}

}

Capture::Capture(const std::string& uri) : uri_(uri), live_(SourceConfig{uri}.is_live()) {
    count_broken_images();
    if (!open()) {
        throw std::runtime_error("Cannot open the video source");
    }
    clock_ = FrameClock(source_.get(cv::CAP_PROP_FPS));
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

int Capture::broken_images() { return broken_image_count; }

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
        const auto camera_time =
            offset_ + std::chrono::microseconds(static_cast<std::int64_t>(ms * 1000));
        // Skip frames without a valid time
        if (next_index_ > 0 && camera_time <= last_camera_time_) {
            continue;
        }
        last_camera_time_ = camera_time;
        frame.timestamp = clock_.time(camera_time);
        frame.index = next_index_++;
        return frame;
    }
}

}