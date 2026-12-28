#include <cstdlib>
#include <exception>
#include <iostream>
#include <opencv2/core.hpp>

#include "traffic/capture.hpp"
#include "traffic/config.hpp"

int main(int argc, char** argv) {
    const char* path = argc > 1 ? argv[1] : "configs/config.yaml";
    try {
        const traffic::Config config = traffic::load_config(path);

        std::cout << "source: " << (config.source.is_live() ? "live stream" : "video file") << '\n'
                  << "model:  " << config.detection.model << " @ " << config.detection.imgsz << '\n'
                  << "opencv: " << CV_VERSION << '\n';

        traffic::Capture capture(config.source.uri);
        for (int i = 0; i < 100; ++i) {
            const auto frame = capture.next();
            if (!frame) {
                break;
            }
            std::cout << "frame " << frame->index << "  " << frame->timestamp.count() / 1000
                      << " ms  " << frame->image.cols << 'x' << frame->image.rows << '\n';
        }
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
