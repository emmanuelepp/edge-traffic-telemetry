#pragma once

#include <mosquitto.h>

#include <chrono>
#include <cstddef>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

#include "traffic/config.hpp"
#include "traffic/counter.hpp"

namespace traffic {

[[nodiscard]] std::string to_json(const Passage& passage, const std::string& id,
                                  std::chrono::system_clock::time_point time);

class Publisher {
public:
    Publisher(const MqttConfig& config, std::filesystem::path outbox,
              std::function<void(const std::string&)> notify = {});
    ~Publisher();
    Publisher(const Publisher&) = delete;
    Publisher& operator=(const Publisher&) = delete;

    void send(const Passage& passage, std::chrono::system_clock::time_point time);
    [[nodiscard]] std::size_t unsent() const;

private:
    void send_next();
    void on_connect(int result);
    void on_disconnect(int reason);
    void on_publish(int message);
    void tell(const std::string& news);

    std::filesystem::path outbox_;
    std::function<void(const std::string&)> notify_;
    std::string run_;
    std::string last_news_;
    mutable std::mutex mutex_;
    std::deque<std::filesystem::path> waiting_;
    std::optional<int> in_flight_;
    bool is_connected_ = false;
    std::unique_ptr<mosquitto, decltype(&mosquitto_destroy)> client_;
};

}
