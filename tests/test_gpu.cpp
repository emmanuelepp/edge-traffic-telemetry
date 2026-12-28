#include <NvInfer.h>
#include <cuda_runtime_api.h>
#include <gtest/gtest.h>

namespace {

TEST(Gpu, TensorRtMatchesItsHeaders) {
    EXPECT_EQ(getInferLibVersion(), NV_TENSORRT_VERSION);
}

TEST(Gpu, FindsADevice) {
    int device_count = 0;
    ASSERT_EQ(cudaGetDeviceCount(&device_count), cudaSuccess);
    EXPECT_GE(device_count, 1);
}

}