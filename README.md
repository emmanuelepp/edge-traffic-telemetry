# edge-traffic-telemetry

A camera watches the street and a Jetson Orin Nano turns the video into data: the type, color, and speed of each vehicle that passes. A Raspberry Pi stores it and shows it on a dashboard.

![Two cars on the street, each in a box with its type, color, and speed: a white one at 21 mph and a black one at 25 mph](docs/detection.png)

![The same street 1.6 seconds later: a red car at 14 mph arrives behind the same white car at 21 mph](docs/detection-2.png)

Each label is what gets saved for that vehicle. The second picture is 1.6 seconds later, so the white car is the same one.

This is the dashboard after about 45 minutes of traffic:

![Dashboard with 367 vehicles, an average speed of 28 mph, and charts of vehicles per hour, speeds, types, and colors](docs/dashboard.png)

## How it works

![Architecture: an IP camera streams to the Jetson, which detects, tracks, and measures each vehicle, then sends one record per vehicle over MQTT to a Raspberry Pi, which stores it and shows it on a dashboard](docs/architecture.png)

YOLOv8s finds the vehicles in each frame, a tracker follows them, and each one counts once, when it crosses a line. The pipeline is C++20 with TensorRT. Python is only used on the PC, to prepare the model and measure the street.

## Try it without a Jetson

The pipeline needs the Jetson's GPU, but the rest of the code and its tests run on any PC. On Ubuntu 24.04:

```bash
sudo apt install git cmake g++ libopencv-dev libmosquitto-dev
git clone https://github.com/emmanuelepp/edge-traffic-telemetry.git
cd edge-traffic-telemetry
cmake -B build
cmake --build build -j
ctest --test-dir build
```

## Run it on the Jetson

You need TensorRT 11 and a video of a street, or a camera with an `rtsp://` URL.

1. On a PC with [uv](https://docs.astral.sh/uv/), prepare the model:

   ```bash
   uv run tools/export_onnx.py
   uv run tools/quantize.py
   ```

2. Copy `models/yolov8s-960-fp16.onnx` to `models/` on the Jetson and build the engine there. It takes about four minutes:

   ```bash
   trtexec --onnx=models/yolov8s-960-fp16.onnx \
     --saveEngine=models/yolov8s-960-fp16.engine --skipInference
   ```

3. Build the project on the Jetson with the commands above, and make your own configuration:

   ```bash
   cp configs/config.yaml configs/config.local.yaml
   ```

4. Set `source.uri` in that file to your video or camera, and run it:

   ```bash
   ./build/pipeline configs/config.local.yaml
   ```

It prints each vehicle after it passes:

```
┌──────┬────────────┬──────────┬──────────┬──────────┐
│    # │ Type       │ Color    │    Speed │     Time │
├──────┼────────────┼──────────┼──────────┼──────────┤
│    1 │ car        │ white    │   31 mph │ 11:59:35 │
│    2 │ truck      │ gray     │   10 mph │ 11:59:33 │
│    3 │ car        │ black    │   34 mph │ 11:59:42 │
└──────┴────────────┴──────────┴──────────┴──────────┘
  35.7 ms per frame  3 vehicles  2 broken images
```

Type and time work right away. Color, speed, and the dashboard need to know your camera and your street: see [docs/setup.md](docs/setup.md).

## Results

YOLOv8s at 960x960 on the Jetson Orin Nano:

| Precision | Time per frame | 99% of frames under | Power at 20 FPS | mAP50-95 on COCO | Vehicles found on this street |
|---|---|---|---|---|---|
| FP32 | 52.6 ms | 54.3 ms | 15.2 W | 0.468 | 51% |
| **FP16** | 31.5 ms | 34.1 ms | 10.1 W | 0.467 | 51% |
| INT8 | 27.7 ms | 30.4 ms | 7.9 W | 0.458 | 46% |

The pipeline uses FP16: it is as accurate as FP32 and fast enough for the camera, which sends a frame every 50 ms. The last column looks at single frames, but a vehicle appears in dozens of them, so it has many chances to be seen.

How this was measured, and how to repeat it: [docs/benchmark.md](docs/benchmark.md).

## Limits

- The speed is an average of up to three seconds before the line, and it hasn't been compared yet with a car of known speed.
- The color was right in 88 of 104 vehicles, all on a sunny day. Silver cars in strong sun can come out white.
- Only vehicles that go from left to right are counted.

## License

[MIT](LICENSE)
