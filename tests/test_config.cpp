#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

#include "traffic/config.hpp"

namespace {

constexpr const char* kValid = R"(
source: {uri: "clip.mp4"}
detection: {model: "models/yolov8n.pt", engine: "models/yolov8n.engine",
            imgsz: 640, confidence_threshold: 0.1, iou_threshold: 0.7, classes: [2, 3, 5, 7]}
tracking: {start_confidence: 0.5, max_distance: 3.0, max_lost_seconds: 1.5}
counting: {line: 0.72}
output: {save_frames: true, frames_dir: "output/frames", frame_interval: 30}
)";

class ConfigTest : public ::testing::Test {
protected:
    void SetUp() override {
        const auto* test = ::testing::UnitTest::GetInstance()->current_test_info();
        path_ = std::filesystem::path(::testing::TempDir()) /
                (std::string("traffic_") + test->name() + ".yaml");
    }
    void TearDown() override { std::filesystem::remove(path_); }

    traffic::Config load(const std::string& yaml) {
        std::ofstream(path_) << yaml;
        return traffic::load_config(path_);
    }

    std::string error_for(const std::string& yaml) {
        try {
            (void)load(yaml);
        } catch (const std::runtime_error& error) {
            return error.what();
        }
        return "";
    }

    static std::string replaced(std::string text, const std::string& from, const std::string& to) {
        return text.replace(text.find(from), from.size(), to);
    }

    static std::string with_zone(const std::string& zone) {
        return replaced(kValid, "[2, 3, 5, 7]", "[2, 3, 5, 7], zone: " + zone);
    }

    std::filesystem::path path_;
};

TEST_F(ConfigTest, ReadsEveryField) {
    const auto config = load(kValid);
    EXPECT_EQ(config.source.uri, "clip.mp4");
    EXPECT_EQ(config.detection.model, "models/yolov8n.pt");
    EXPECT_EQ(config.detection.engine, "models/yolov8n.engine");
    EXPECT_EQ(config.detection.imgsz, 640);
    EXPECT_FLOAT_EQ(config.detection.confidence_threshold, 0.1F);
    EXPECT_FLOAT_EQ(config.detection.iou_threshold, 0.7F);
    EXPECT_EQ(config.detection.classes, (std::vector<int>{2, 3, 5, 7}));
    EXPECT_FLOAT_EQ(config.tracking.start_confidence, 0.5F);
    EXPECT_FLOAT_EQ(config.tracking.max_distance, 3.0F);
    EXPECT_FLOAT_EQ(config.tracking.max_lost_seconds, 1.5F);
    EXPECT_FLOAT_EQ(config.counting.line, 0.72F);
    EXPECT_TRUE(config.output.save_frames);
    EXPECT_EQ(config.output.frames_dir, "output/frames");
    EXPECT_EQ(config.output.frame_interval, 30);
}

TEST_F(ConfigTest, TellsFilesFromLiveStreams) {
    EXPECT_FALSE(load(kValid).source.is_live());
    EXPECT_TRUE(load(replaced(kValid, "clip.mp4", "rtsp://cam/Preview_01_main")).source.is_live());
}

TEST_F(ConfigTest, ReadsTheFrameRate) {
    EXPECT_FALSE(load(kValid).source.fps);

    const auto with_rate = [](const std::string& rate) {
        return replaced(kValid, "\"clip.mp4\"", "\"clip.mp4\", fps: " + rate);
    };
    EXPECT_EQ(load(with_rate("20")).source.fps, 20.0);
    EXPECT_NE(error_for(with_rate("0")).find("source.fps"), std::string::npos);
    EXPECT_NE(error_for(with_rate("fast")).find("source.fps"), std::string::npos);
}

TEST_F(ConfigTest, NamesTheMissingKey) {
    EXPECT_NE(error_for(replaced(kValid, "imgsz: 640, ", "")).find("detection.imgsz"),
              std::string::npos);
}

TEST_F(ConfigTest, ReadsTheRoad) {
    EXPECT_FALSE(load(kValid).road);

    const std::string road =
        "road: {focal: 0.68, center: [0.5, 0.45], distortion: [-0.37, 0.1], "
        "homography: [1, 2, 3, 4, 5, 6, 7, 8, 9]}\n";
    const auto config = load(kValid + road);

    ASSERT_TRUE(config.road);
    EXPECT_DOUBLE_EQ(config.road->focal, 0.68);
    EXPECT_FLOAT_EQ(config.road->center.y, 0.45F);
    EXPECT_DOUBLE_EQ(config.road->distortion[0], -0.37);
    EXPECT_DOUBLE_EQ(config.road->homography(1, 2), 6.0);
    EXPECT_NE(error_for(kValid + replaced(road, ", 9]", "]")).find("road.homography"),
              std::string::npos);
    EXPECT_NE(error_for(kValid + replaced(road, "0.68", "0")).find("road.focal"),
              std::string::npos);
}

TEST_F(ConfigTest, ReadsTheDataServer) {
    EXPECT_FALSE(load(kValid).mqtt);

    const std::string mqtt = "mqtt: {host: server, port: 1883, user: jetson, password: secret}\n";
    const auto config = load(kValid + mqtt);

    ASSERT_TRUE(config.mqtt);
    EXPECT_EQ(config.mqtt->host, "server");
    EXPECT_EQ(config.mqtt->port, 1883);
    EXPECT_EQ(config.mqtt->user, "jetson");
    EXPECT_EQ(config.mqtt->password, "secret");
    EXPECT_NE(error_for(kValid + replaced(mqtt, "1883", "0")).find("mqtt.port"), std::string::npos);
    EXPECT_NE(error_for(kValid + replaced(mqtt, ", user: jetson", "")).find("mqtt.user"),
              std::string::npos);
}

TEST_F(ConfigTest, ReadsTheColor) {
    EXPECT_FALSE(load(kValid).color);

    const std::string color = "color: {black: 4.2, white: 7.4}\n";
    const auto config = load(kValid + color);

    ASSERT_TRUE(config.color);
    EXPECT_FLOAT_EQ(config.color->black, 4.2F);
    EXPECT_FLOAT_EQ(config.color->white, 7.4F);
    EXPECT_NE(error_for(kValid + replaced(color, "4.2", "8")).find("color.black"),
              std::string::npos);
    EXPECT_NE(error_for(kValid + replaced(color, "4.2", "0")).find("color.black"),
              std::string::npos);
    EXPECT_NE(error_for(kValid + replaced(color, ", white: 7.4", "")).find("color.white"),
              std::string::npos);
}

TEST_F(ConfigTest, RejectsInvalidValues) {
    EXPECT_NE(error_for(replaced(kValid, "640", "big")).find("detection.imgsz"), std::string::npos);
    EXPECT_NE(error_for(replaced(kValid, "640", "650")).find("multiple of 32"), std::string::npos);
    EXPECT_NE(error_for(replaced(kValid, "0.1", "1.1")).find("between 0 and 1"), std::string::npos);
    EXPECT_NE(error_for(replaced(kValid, "0.5", "0.05")).find("start_confidence"),
              std::string::npos);
    EXPECT_NE(error_for(replaced(kValid, "3.0", "0")).find("max_distance"), std::string::npos);
    EXPECT_NE(error_for(replaced(kValid, "1.5", "0")).find("max_lost_seconds"), std::string::npos);
    EXPECT_NE(error_for(replaced(kValid, "0.7", "1.7")).find("iou_threshold"), std::string::npos);
    EXPECT_NE(error_for(replaced(kValid, "0.72", "1.72")).find("counting.line"), std::string::npos);
}

TEST_F(ConfigTest, ReadsTheZone) {
    EXPECT_TRUE(load(kValid).detection.zone.empty());

    const auto zone = load(with_zone("[[0, 0.4], [1, 0.5], [0.5, 0.9]]")).detection.zone;

    ASSERT_EQ(zone.size(), 3U);
    EXPECT_EQ(zone[1], cv::Point2f(1.0F, 0.5F));
}

TEST_F(ConfigTest, RejectsAnInvalidZone) {
    EXPECT_NE(error_for(with_zone("[[0, 0.4], [1, 0.5]]")).find("at least 3"), std::string::npos);
    EXPECT_NE(error_for(with_zone("[[0, 400], [1, 0.5], [0.5, 0.9]]")).find("between 0 and 1"),
              std::string::npos);
    EXPECT_NE(error_for(with_zone("[[0], [1, 0.5], [0.5, 0.9]]")).find("[x, y]"),
              std::string::npos);
    EXPECT_NE(error_for(with_zone("road")).find("detection.zone"), std::string::npos);
}

TEST_F(ConfigTest, ReportsMissingFile) {
    EXPECT_THROW((void)traffic::load_config("does/not/exist.yaml"), std::runtime_error);
}

TEST(RepoConfig, DefaultConfigIsValid) {
    EXPECT_NO_THROW((void)traffic::load_config(PROJECT_ROOT "/configs/config.yaml"));
}

}  // namespace
