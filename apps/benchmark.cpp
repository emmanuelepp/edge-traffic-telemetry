#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <numeric>
#include <opencv2/imgcodecs.hpp>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "traffic/config.hpp"
#include "traffic/detector.hpp"
#include "traffic/engine.hpp"
#include "traffic/preprocess.hpp"

namespace {

using Clock = std::chrono::steady_clock;
using Milliseconds = std::chrono::duration<double, std::milli>;

constexpr int kWarmupRuns = 100;
constexpr int kTimedRuns = 500;
constexpr int kPacedFrames = 200;
constexpr std::chrono::milliseconds kFramePeriod{50};
constexpr std::chrono::milliseconds kPowerPeriod{20};

std::filesystem::path find_power_sensor() {
    for (const auto& entry : std::filesystem::directory_iterator("/sys/class/hwmon")) {
        std::string name;
        std::ifstream(entry.path() / "name") >> name;
        if (name == "ina3221") {
            return entry.path();
        }
    }
    throw std::runtime_error("Cannot find the power sensor");
}

class PowerMeter {
public:
    PowerMeter() : sensor_(find_power_sensor()) {
        sampler_ = std::jthread([this](std::stop_token stop) {
            while (!stop.stop_requested()) {
                samples_.push_back(read("in1_input") * read("curr1_input") / 1e6);
                std::this_thread::sleep_for(kPowerPeriod);
            }
        });
    }

    double average_watts() {
        sampler_.request_stop();
        sampler_.join();
        return std::reduce(samples_.begin(), samples_.end()) / static_cast<double>(samples_.size());
    }

private:
    double read(const char* file) const {
        double value = 0.0;
        std::ifstream(sensor_ / file) >> value;
        return value;
    }

    std::filesystem::path sensor_;
    std::vector<double> samples_;
    std::jthread sampler_;
};

struct Result {
    double median_ms = 0.0;
    double p99_ms = 0.0;
    double watts = 0.0;
};

Result measure(int runs, std::chrono::milliseconds period, const std::function<void()>& work) {
    PowerMeter power;
    std::vector<double> times;
    auto next_start = Clock::now();
    for (int run = 0; run < runs; ++run) {
        std::this_thread::sleep_until(next_start);
        const auto start = Clock::now();
        work();
        times.push_back(Milliseconds(Clock::now() - start).count());
        next_start += period;
    }

    Result result;
    result.watts = power.average_watts();
    std::ranges::sort(times);
    result.median_ms = times[times.size() / 2];
    result.p99_ms = times[times.size() * 99 / 100];
    return result;
}

void print(const char* name, const Result& result) {
    std::cout << ", \"" << name << "\": {\"median_ms\": " << result.median_ms
              << ", \"p99_ms\": " << result.p99_ms << ", \"watts\": " << result.watts << '}';
}

}

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: benchmark ENGINE IMAGE\n";
        return EXIT_FAILURE;
    }
    try {
        auto config = traffic::load_config("configs/config.yaml").detection;
        config.engine = argv[1];
        const cv::Mat image = cv::imread(argv[2]);
        if (image.empty()) {
            throw std::runtime_error("Cannot read the image");
        }

        traffic::Engine engine(config.engine);
        traffic::Detector detector(config);
        const auto input = traffic::to_tensor(traffic::letterbox(image, config.imgsz).image);
        const auto run_model = [&] { (void)engine.run(input); };
        const auto run_detector = [&] { (void)detector.detect(image); };

        for (int run = 0; run < kWarmupRuns; ++run) {
            run_model();
            run_detector();
        }

        std::cout << "{\"engine\": \"" << std::filesystem::path(config.engine).stem().string()
                  << '"';
        print("model", measure(kTimedRuns, std::chrono::milliseconds(0), run_model));
        print("detector", measure(kTimedRuns, std::chrono::milliseconds(0), run_detector));
        print("detector_20fps", measure(kPacedFrames, kFramePeriod, run_detector));
        std::cout << "}\n";
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
