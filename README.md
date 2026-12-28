# edge-traffic-telemetry

Vision pipeline for the Jetson Orin Nano that turns live video into traffic data: the type, color, and speed of each passing vehicle. The detector is benchmarked in FP32, FP16, and INT8 for latency, power, and accuracy.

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
- [x] FP32, FP16, and INT8 benchmark (latency, power, and accuracy)
- [ ] Tracking and counting
- [ ] Speed estimation via homography
- [ ] Color classification
- [ ] Telemetry over MQTT
- [ ] Unattended daily runs with systemd

## Benchmark

YOLOv8n at 640x640 on the Jetson Orin Nano, with TensorRT 11.4.1 in the MAXN_SUPER power mode:

| Precision | Model p50 | Model p99 | Detector p50 | Detector p99 | Power at 20 FPS | Energy per inference | mAP50-95 | mAP50 |
|---|---|---|---|---|---|---|---|---|
| FP32 | 8.41 ms | 8.97 ms | 19.3 ms | 20.0 ms | 6.9 W | 135 mJ | 0.397 | 0.565 |
| FP16 | 5.27 ms | 6.38 ms | 13.7 ms | 14.4 ms | 6.0 W | 75 mJ | 0.396 | 0.564 |
| INT8 | 4.82 ms | 5.07 ms | 12.2 ms | 13.2 ms | 5.6 W | 53 mJ | 0.383 | 0.559 |

- **Model** is the time to run the network. **Detector** adds the letterbox, the input conversion, and NMS on a 2880x1616 camera frame. Both run back to back.
- **Power** is the consumption of the whole board while detecting at the camera's 20 FPS. **Energy** uses the power measured while running the network back to back.
- At 20 FPS the GPU lowers its clocks to save power, so the detector takes 29, 28, and 24 ms. All of them fit in the 50 ms between frames.
- **mAP** is measured on the 5,000 images of COCO val2017, only for cars, motorcycles, buses, and trucks.
- Speed and power are the median of three rounds.

The pipeline uses FP16: it takes 37% less time than FP32 with practically the same accuracy. INT8 is the most efficient, but it loses 0.014 of mAP and saves only 1.5 ms per frame over FP16.

## Layout

The pipeline is written in C++ and runs on the Jetson. Python is only used on the workstation to prepare the model.

| Path | Contents |
|---|---|
| `include/traffic/`, `src/` | Pipeline library (C++20) |
| `apps/` | Executables |
| `tests/` | GoogleTest unit tests |
| `tools/` | Model preparation and benchmark |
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

This writes `models/yolov8n-640.onnx`. To make the FP16 and INT8 versions with [ModelOpt](https://github.com/NVIDIA/Model-Optimizer), download the COCO images (about 1 GB) and run:

```bash
uv run tools/download_coco.py
uv run tools/quantize.py
```

## Build the engine

Copy the ONNX files to `models/` on the Jetson and run there:

```bash
for name in yolov8n-640 yolov8n-640-fp16 yolov8n-640-int8; do
  trtexec --onnx=models/$name.onnx --saveEngine=models/$name.engine --skipInference
done
```

Each one takes between one and four minutes. The pipeline only needs the FP16 engine, the other two are for the benchmark. An engine only works on the same kind of GPU and TensorRT version that built it.

## Repeat the benchmark

Copy `datasets/coco/val2017` to the Jetson and run there, with any image from the camera:

```bash
tools/benchmark.sh image.jpg
```

Then copy `output/benchmark` to the workstation and make the table:

```bash
uv run tools/report.py
```

## License

[MIT](LICENSE)
