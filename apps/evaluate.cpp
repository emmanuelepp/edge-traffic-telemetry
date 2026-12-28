#include <algorithm>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <opencv2/imgcodecs.hpp>
#include <stdexcept>
#include <vector>

#include "traffic/config.hpp"
#include "traffic/detector.hpp"

int main(int argc, char** argv) {
    if (argc != 4) {
        std::cerr << "usage: evaluate ENGINE IMAGES_DIR OUTPUT_JSON\n";
        return EXIT_FAILURE;
    }
    try {
        auto config = traffic::load_config("configs/config.yaml").detection;
        config.engine = argv[1];
        config.confidence_threshold = 0.001F;
        traffic::Detector detector(config);

        std::vector<std::filesystem::path> paths;
        for (const auto& entry : std::filesystem::directory_iterator(argv[2])) {
            if (entry.path().extension() == ".jpg") {
                paths.push_back(entry.path());
            }
        }
        std::ranges::sort(paths);

        std::ofstream output(argv[3]);
        if (!output) {
            throw std::runtime_error("Cannot write the output file");
        }
        output << '[';
        const char* separator = "\n";
        for (const auto& path : paths) {
            const cv::Mat image = cv::imread(path.string());
            if (image.empty()) {
                throw std::runtime_error("Cannot read " + path.filename().string());
            }
            for (const auto& [box, class_id, confidence] : detector.detect(image)) {
                output << separator << "{\"image\": \"" << path.stem().string()
                       << "\", \"class_id\": " << class_id << ", \"confidence\": " << confidence
                       << ", \"box\": [" << box.x << ", " << box.y << ", " << box.width << ", "
                       << box.height << "]}";
                separator = ",\n";
            }
        }
        output << "\n]\n";
        std::cout << paths.size() << " images\n";
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
