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
- [ ] Letterbox and NMS
- [ ] Vehicle detection and type with TensorRT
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

Tested with OpenCV 4.6 on Ubuntu 24.04 (x86-64) and OpenCV 4.8 on the Jetson.

```bash
cmake -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

## Run

Create a local configuration and set `source.uri` to a video file or an `rtsp://` URL:

```bash
cp configs/config.yaml configs/config.local.yaml
./build/pipeline configs/config.local.yaml
```

Camera URLs carry a password, so keep them in `configs/config.local.yaml`, which Git ignores.

For now the pipeline reads the source and prints the time of one in every 20 frames. If the camera drops, it reconnects and the clock keeps going:

```
frame 60  3030 ms  2880x1616
camera lost, reconnecting
camera back
frame 80  16339 ms  2880x1616
```

## Export the model

On the workstation, with [uv](https://docs.astral.sh/uv/) installed:

```bash
uv run tools/export_onnx.py
```

This writes `models/yolov8n-640.onnx`.

## License

[MIT](LICENSE)
