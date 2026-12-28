#pragma once

#include <NvInferRuntime.h>
#include <cuda_runtime_api.h>

#include <cstddef>
#include <memory>
#include <span>
#include <string>

namespace traffic {

class Engine {
public:
    explicit Engine(const std::string& path);

    [[nodiscard]] std::span<const float> run(std::span<const float> image);

private:
    struct FreeBuffer {
        void operator()(float* buffer) const { cudaFreeHost(buffer); }
    };
    struct DestroyStream {
        void operator()(cudaStream_t stream) const { cudaStreamDestroy(stream); }
    };
    using Buffer = std::unique_ptr<float[], FreeBuffer>;

    [[nodiscard]] std::size_t tensor_size(const char* name) const;
    [[nodiscard]] static Buffer allocate(std::size_t size);

    std::unique_ptr<nvinfer1::IRuntime> runtime_;
    std::unique_ptr<nvinfer1::ICudaEngine> engine_;
    std::unique_ptr<CUstream_st, DestroyStream> stream_;
    std::size_t input_size_ = 0;
    std::size_t output_size_ = 0;
    Buffer input_;
    Buffer output_;
    std::unique_ptr<nvinfer1::IExecutionContext> context_;
};

}
