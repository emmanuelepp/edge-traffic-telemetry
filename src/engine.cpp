#include "traffic/engine.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace traffic {
namespace {

constexpr const char* kInputName = "images";
constexpr const char* kOutputName = "output0";

class Logger : public nvinfer1::ILogger {
    void log(Severity severity, const char* message) noexcept override {
        if (severity <= Severity::kWARNING) {
            std::cerr << "tensorrt: " << message << '\n';
        }
    }
};

Logger logger;

void check(cudaError_t result) {
    if (result != cudaSuccess) {
        throw std::runtime_error(std::string("CUDA error: ") + cudaGetErrorString(result));
    }
}

std::vector<char> read_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Cannot open the engine: " + path);
    }
    std::vector<char> content(std::filesystem::file_size(path));
    file.read(content.data(), static_cast<std::streamsize>(content.size()));
    return content;
}

}

Engine::Engine(const std::string& path) {
    const std::vector<char> content = read_file(path);

    runtime_.reset(nvinfer1::createInferRuntime(logger));
    engine_.reset(runtime_->deserializeCudaEngine(content.data(), content.size()));
    if (!engine_) {
        throw std::runtime_error("Cannot load the engine: " + path);
    }

    cudaStream_t stream = nullptr;
    check(cudaStreamCreate(&stream));
    stream_.reset(stream);

    input_size_ = tensor_size(kInputName);
    output_size_ = tensor_size(kOutputName);
    input_ = allocate(input_size_);
    output_ = allocate(output_size_);

    context_.reset(engine_->createExecutionContext());
    context_->setTensorAddress(kInputName, input_.get());
    context_->setTensorAddress(kOutputName, output_.get());
}

std::span<const float> Engine::run(std::span<const float> image) {
    if (image.size() != input_size_) {
        throw std::invalid_argument("The image does not have the size the model expects");
    }
    std::ranges::copy(image, input_.get());

    if (!context_->enqueueV3(stream_.get())) {
        throw std::runtime_error("TensorRT could not run the model");
    }
    check(cudaStreamSynchronize(stream_.get()));

    return {output_.get(), output_size_};
}

std::size_t Engine::tensor_size(const char* name) const {
    const nvinfer1::Dims shape = engine_->getTensorShape(name);
    if (shape.nbDims < 1 || engine_->getTensorDataType(name) != nvinfer1::DataType::kFLOAT) {
        throw std::runtime_error(std::string("The engine needs a float tensor called ") + name);
    }

    std::size_t size = 1;
    for (int index = 0; index < shape.nbDims; ++index) {
        size *= static_cast<std::size_t>(shape.d[index]);
    }
    return size;
}

Engine::Buffer Engine::allocate(std::size_t size) {
    void* memory = nullptr;
    check(cudaHostAlloc(&memory, size * sizeof(float), cudaHostAllocDefault));
    return Buffer(static_cast<float*>(memory));
}

}
