# edge-traffic-telemetry

Vision pipeline for the Jetson Orin Nano that turns live video into traffic data: the type, color, and speed of each passing vehicle. The detector will be benchmarked in FP32, FP16, and INT8 for latency, power, and accuracy.

A fixed camera watches a street and the Jetson processes the video on the device. Only data leaves it, never video.

## Architecture

![Architecture: an IP camera streams to the Jetson, which detects, tracks, and measures each vehicle, then sends one record per vehicle to a Raspberry Pi over MQTT](docs/architecture.png)

The editable source is [docs/architecture.drawio](docs/architecture.drawio).

## Status

Work in progress.

- [x] Configuration loading and validation
- [x] YOLOv8n export to ONNX
- [x] Capture from a video file or RTSP camera, with automatic reconnection
- [x] Letterbox and NMS
- [x] Vehicle detection and type with TensorRT
- [ ] FP32, FP16, and INT8 benchmark (latency, power, and accuracy)
- [ ] Tracking and counting
- [ ] Speed estimation via homography
- [ ] Color classification
- [ ] Telemetry over MQTT
- [ ] Unattended daily runs with systemd

## Layout

The pipeline is written in C++ and runs on the Jetson. Python is only used on the workstation to prepare the model.

| Path | Contents |
|---|---|
| `include/traffic/`, `src/` | Pipeline library (C++20) |
| `apps/` | Executables |
| `tests/` | GoogleTest unit tests |
| `tools/` | Python tools for the model |
| `configs/` | YAML configuration |
| `docs/` | Architecture diagram |
| `results/` | Benchmark results |

## Build and test

Requires CMake 3.24+, a C++20 compiler, and OpenCV 4 with FFmpeg support (`sudo apt install libopencv-dev` on Ubuntu). CMake downloads yaml-cpp and GoogleTest if they are not installed.

The pipeline itself also needs CUDA and TensorRT 11. Without them, CMake builds only the code that doesn't need a GPU and its tests.

Tested with OpenCV 4.6 on Ubuntu 24.04 (x86-64) and OpenCV 4.8 on the Jetson.

```bash
cmake -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

## Run

The pipeline runs on the Jetson and needs the engine described in [Build the engine](#build-the-engine).

Create a local configuration and set `source.uri` to a video file or an `rtsp://` URL:

```bash
cp configs/config.yaml configs/config.local.yaml
./build/pipeline configs/config.local.yaml
```

Camera URLs carry a password, so keep them in `configs/config.local.yaml`, which Git ignores.

For now the pipeline looks for vehicles in every frame and prints one in every 20, with the type and confidence of each vehicle:

```
frame 20  333 ms  detected in 18.75 ms  car 0.89 car 0.87 car 0.87 car 0.85 car 0.81 car 0.61 car 0.54
frame 40  667 ms  detected in 19.75 ms  car 0.86 car 0.85 car 0.84 car 0.82 car 0.82 car 0.70
```

If the camera drops, it reconnects and the clock keeps going.

## Export the model

On the workstation, with [uv](https://docs.astral.sh/uv/) installed:

```bash
uv run tools/export_onnx.py
```

This writes `models/yolov8n-640.onnx`.

## Build the engine

Copy `models/yolov8n-640.onnx` to `models/` on the Jetson and run there:

```bash
trtexec --onnx=models/yolov8n-640.onnx --saveEngine=models/yolov8n-640.engine --skipInference
```

It takes about 100 seconds. The engine only works on the same kind of GPU and TensorRT version that built it.

## License

[MIT](LICENSE)
