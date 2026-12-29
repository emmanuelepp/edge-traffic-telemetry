#include "traffic/publisher.hpp"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>

#include "traffic/color.hpp"
#include "traffic/postprocess.hpp"
#include "traffic/road.hpp"

namespace traffic {

namespace {

using std::chrono::system_clock;

constexpr const char* kTopic = "traffic/vehicles";
constexpr int kAtLeastOnce = 1;
constexpr int kKeepAliveSeconds = 15;
constexpr int kMaxRetrySeconds = 30;
constexpr std::string_view kConnected = "data server connected";

std::int64_t to_milliseconds(system_clock::time_point time) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count();
}

void check(int result, const std::string& action) {
    if (result != MOSQ_ERR_SUCCESS) {
        throw std::runtime_error("cannot " + action + ": " + mosquitto_strerror(result));
    }
}

void save(const std::filesystem::path& file, const std::string& text) {
    const std::filesystem::path unfinished = file.string() + ".tmp";
    std::ofstream output(unfinished);
    output << text;
    output.close();
    if (!output) {
        throw std::runtime_error("cannot write in '" + file.parent_path().string() + "'");
    }
    std::filesystem::rename(unfinished, file);
}

std::deque<std::filesystem::path> saved_messages(const std::filesystem::path& outbox) {
    std::deque<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(outbox)) {
        if (entry.path().extension() == ".json") {
            files.push_back(entry.path());
        }
    }
    std::ranges::sort(files);
    return files;
}

}

std::string to_json(const Passage& passage, const std::string& id, system_clock::time_point time) {
    std::ostringstream json;
    json << R"({"id":")" << id << R"(","time":)" << to_milliseconds(time) << R"(,"type":")"
         << vehicle_type(passage.class_id) << '"';
    if (passage.color) {
        json << R"(,"color":")" << color_name(*passage.color) << '"';
    }
    if (passage.speed) {
        json << R"(,"speed_mph":)" << std::fixed << std::setprecision(1) << to_mph(*passage.speed);
    }
    json << '}';
    return json.str();
}

Publisher::Publisher(const MqttConfig& config, std::filesystem::path outbox,
                     std::function<void(const std::string&)> notify)
    : outbox_(std::move(outbox)),
      notify_(std::move(notify)),
      run_(std::to_string(to_milliseconds(system_clock::now()))),
      last_news_(kConnected),
      client_(nullptr, mosquitto_destroy) {
    std::filesystem::create_directories(outbox_);
    waiting_ = saved_messages(outbox_);
    mosquitto_lib_init();
    client_.reset(mosquitto_new(nullptr, true, this));
    if (!client_) {
        throw std::runtime_error("cannot create the MQTT client");
    }
    mosquitto* client = client_.get();
    check(mosquitto_username_pw_set(client, config.user.c_str(), config.password.c_str()),
          "set the MQTT user");
    mosquitto_reconnect_delay_set(client, 1, kMaxRetrySeconds, true);
    mosquitto_connect_callback_set(client, [](mosquitto*, void* self, int result) {
        static_cast<Publisher*>(self)->on_connect(result);
    });
    mosquitto_disconnect_callback_set(client, [](mosquitto*, void* self, int reason) {
        static_cast<Publisher*>(self)->on_disconnect(reason);
    });
    mosquitto_publish_callback_set(client, [](mosquitto*, void* self, int message) {
        static_cast<Publisher*>(self)->on_publish(message);
    });
    check(mosquitto_loop_start(client), "start the MQTT client");
    mosquitto_connect_async(client, config.host.c_str(), config.port, kKeepAliveSeconds);
}

Publisher::~Publisher() {
    mosquitto_disconnect(client_.get());
    mosquitto_loop_stop(client_.get(), true);
}

void Publisher::send(const Passage& passage, system_clock::time_point time) {
    std::ostringstream id;
    id << run_ << '-' << std::setfill('0') << std::setw(6) << passage.number;
    const auto file = outbox_ / (id.str() + ".json");
    save(file, to_json(passage, id.str(), time));
    const std::lock_guard lock(mutex_);
    waiting_.push_back(file);
    send_next();
}

std::size_t Publisher::unsent() const {
    const std::lock_guard lock(mutex_);
    return waiting_.size();
}

void Publisher::send_next() {
    if (!is_connected_ || in_flight_ || waiting_.empty()) {
        return;
    }
    std::ifstream input(waiting_.front());
    const std::string text{std::istreambuf_iterator<char>(input), {}};
    int message = 0;
    if (mosquitto_publish(client_.get(), &message, kTopic, static_cast<int>(text.size()),
                          text.data(), kAtLeastOnce, false) == MOSQ_ERR_SUCCESS) {
        in_flight_ = message;
    }
}

void Publisher::on_connect(int result) {
    tell(result == 0 ? std::string(kConnected)
                     : "data server: " + std::string(mosquitto_connack_string(result)));
    const std::lock_guard lock(mutex_);
    is_connected_ = result == 0;
    in_flight_.reset();
    send_next();
}

void Publisher::on_disconnect(int reason) {
    if (reason != 0 && last_news_ == kConnected) {
        tell("data server lost, saving vehicles");
    }
    const std::lock_guard lock(mutex_);
    is_connected_ = false;
}

void Publisher::on_publish(int message) {
    const std::lock_guard lock(mutex_);
    if (in_flight_ == message) {
        std::error_code ignored;
        std::filesystem::remove(waiting_.front(), ignored);
        waiting_.pop_front();
        in_flight_.reset();
        send_next();
    }
}

void Publisher::tell(const std::string& news) {
    if (news != last_news_) {
        last_news_ = news;
        if (notify_) {
            notify_(news);
        }
    }
}

}
