#include "traffic/capture.hpp"

#include <dlfcn.h>

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstddef>
#include <opencv2/videoio.hpp>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <utility>

namespace traffic {

namespace {

using MessageHandler = void (*)(void*, int, const char*, std::va_list);

constexpr std::size_t kMaxReady = 4;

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

Capture::Capture(SourceConfig config, std::function<void(const std::string&)> notify)
    : config_(std::move(config)), notify_(std::move(notify)) {
    count_broken_images();
    if (!open()) {
        throw std::runtime_error("Cannot open the video source");
    }
    clock_ = FrameClock(frame_rate());
    start_ = std::chrono::steady_clock::now();
    if (config_.is_live()) {
        reader_ = std::jthread([this](const std::stop_token& stop) { keep_reading(stop); });
    }
}

bool Capture::open() {
    return source_.open(
        config_.uri, cv::CAP_FFMPEG,
        {cv::CAP_PROP_OPEN_TIMEOUT_MSEC, 5000, cv::CAP_PROP_READ_TIMEOUT_MSEC, 5000});
}

double Capture::frame_rate() const { return config_.fps.value_or(source_.get(cv::CAP_PROP_FPS)); }

void Capture::reconnect(const std::stop_token& stop) {
    if (notify_) {
        notify_("camera lost, reconnecting");
    }
    while (!stop.stop_requested() && !open()) {
        std::this_thread::sleep_for(std::chrono::seconds(2));
    }
    // The camera clock starts again at 0
    offset_ = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - start_);
    clock_.restart(frame_rate());
    if (notify_ && !stop.stop_requested()) {
        notify_("camera back");
    }
}

int Capture::broken_images() { return broken_image_count; }

std::optional<Frame> Capture::next() {
    std::optional<Frame> frame;
    if (config_.is_live()) {
        std::unique_lock lock(mutex_);
        has_frames_.wait(lock, [this] { return !ready_.empty(); });
        frame = std::move(ready_.front());
        ready_.pop_front();
    } else {
        frame = read({});
    }
    if (frame) {
        frame->index = next_index_++;
    }
    return frame;
}

void Capture::keep_reading(const std::stop_token& stop) {
    while (auto frame = read(stop)) {
        const std::lock_guard lock(mutex_);
        if (ready_.size() == kMaxReady) {
            ready_.pop_front();
        }
        ready_.push_back(std::move(*frame));
        has_frames_.notify_one();
    }
}

std::optional<Frame> Capture::read(const std::stop_token& stop) {
    while (!stop.stop_requested()) {
        while (!ended_ && !clock_.is_ready()) {
            ended_ = !fetch();
        }
        if (!waiting_.empty()) {
            Frame frame = std::move(waiting_.front());
            waiting_.pop_front();
            frame.timestamp = clock_.take();
            return frame;
        }
        if (!config_.is_live()) {
            break;
        }
        reconnect(stop);
        ended_ = false;
    }
    return std::nullopt;
}

bool Capture::fetch() {
    Frame frame;
    if (!source_.read(frame.image)) {
        return false;
    }
    frame.arrival = std::chrono::system_clock::now();
    const double ms = source_.get(cv::CAP_PROP_POS_MSEC);
    const auto camera_time =
        offset_ + std::chrono::microseconds(static_cast<std::int64_t>(ms * 1000));
    // Skip frames without a valid time
    if (!last_camera_time_ || camera_time > *last_camera_time_) {
        last_camera_time_ = camera_time;
        clock_.add(camera_time);
        waiting_.push_back(std::move(frame));
    }
    return true;
}

}
