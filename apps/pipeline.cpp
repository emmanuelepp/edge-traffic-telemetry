#include <cstdlib>
#include <exception>
#include <iostream>

#include "traffic/config.hpp"

int main(int argc, char** argv) {
    const char* path = argc > 1 ? argv[1] : "configs/config.yaml";
    try {
        const traffic::Config config = traffic::load_config(path);
        // The URI is not printed: an rtsp:// URL carries the camera password.
        std::cout << "source: " << (config.source.is_live() ? "live stream" : "video file") << '\n'
                  << "model:  " << config.detection.model << " @ " << config.detection.imgsz
                  << '\n';
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
