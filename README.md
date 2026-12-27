# edge-traffic-telemetry

Vision pipeline for the Jetson Orin Nano that emits traffic telemetry: vehicle counting, color classification, and speed estimation via homography. Measured under a latency and power budget, in FP32, FP16, and INT8.

A fixed camera watches a street and the Jetson processes the video on the device. Only data leaves it, never video.

## Status

Work in progress.

- [x] Configuration loading and validation
- [x] YOLOv8n export to ONNX
- [ ] Capture from a video file or RTSP camera
- [ ] Detection with TensorRT
- [ ] FP32, FP16, and INT8 benchmark (latency and power)
- [ ] Tracking and counting
- [ ] Speed estimation via homography
- [ ] Color classification
- [ ] Telemetry over MQTT

## Layout

The pipeline is written in C++ and runs on the Jetson. Python is only used on the workstation to prepare the model.

| Path | Contents |
|---|---|
| `include/traffic/`, `src/` | Pipeline library (C++20) |
| `apps/` | Executables |
| `tests/` | GoogleTest unit tests |
| `tools/` | Python tools for the model |
| `configs/` | YAML configuration |
| `results/` | Benchmark results |

## Build and test

Requires CMake 3.24+ and a C++20 compiler. CMake downloads yaml-cpp and GoogleTest if they are not installed.

```bash
cmake -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

## Run

```bash
./build/pipeline configs/config.yaml
```

`source.uri` accepts a video file or an `rtsp://` URL. Camera URLs carry a password, so keep them in `configs/config.local.yaml`, which Git ignores.

## Export the model

On the workstation, with [uv](https://docs.astral.sh/uv/) installed:

```bash
uv run tools/export_onnx.py
```

This writes `models/yolov8n-640.onnx`.

## License

See [LICENSE](LICENSE).
