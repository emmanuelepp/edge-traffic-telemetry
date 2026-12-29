# edge-traffic-telemetry

Vision pipeline for the Jetson Orin Nano that turns live video into traffic data: the type, color, and speed of each passing vehicle. The detector is benchmarked in FP32, FP16, and INT8 for latency, power, and accuracy.

A fixed camera watches a street and the Jetson processes the video on the device. Only data leaves it, never video.

![Two cars on the street, each in a box with its type, color, and speed: a white one at 21 mph and a black one at 25 mph](docs/detection.png)

![The same street 1.6 seconds later: a red car at 14 mph arrives behind the same white car at 21 mph](docs/detection-2.png)

The second picture is 1.6 seconds after the first, with the same white car. Each label is the record saved for that vehicle. The speed is an average, measured before the vehicle crosses the counting line.

The records end up on a dashboard, here after about 45 minutes of traffic:

![Dashboard with 367 vehicles, an average speed of 28 mph, and charts of vehicles per hour, speeds, types, and colors](docs/dashboard.png)

## Architecture

![Architecture: an IP camera streams to the Jetson, which detects, tracks, and measures each vehicle, then sends one record per vehicle over MQTT to a Raspberry Pi, which stores it and shows it on a dashboard](docs/architecture.png)

The editable source is [docs/architecture.drawio](docs/architecture.drawio).

## Benchmark

YOLOv8s at 960x960 on the Jetson Orin Nano, with TensorRT 11.4.1 in the MAXN_SUPER power mode:

| Precision | Model p50 | Model p99 | Detector p50 | Detector p99 | Power at 20 FPS | Energy per inference | mAP50-95 | mAP50 |
|---|---|---|---|---|---|---|---|---|
| FP32 | 31.59 ms | 32.11 ms | 52.6 ms | 54.3 ms | 15.2 W | 633 mJ | 0.468 | 0.678 |
| FP16 | 15.66 ms | 16.17 ms | 31.5 ms | 34.1 ms | 10.1 W | 305 mJ | 0.467 | 0.678 |
| INT8 | 10.90 ms | 12.75 ms | 27.7 ms | 30.4 ms | 7.9 W | 182 mJ | 0.458 | 0.671 |

- **Model** is the time to run the network. **Detector** adds the letterbox, the input conversion, and NMS on a 2880x1616 camera frame. Both run back to back.
- **Power** is the consumption of the whole board while detecting at the camera's 20 FPS. **Energy** uses the power measured while running the network back to back.
- At 20 FPS the GPU lowers its clocks to save power, so FP16 takes 42 ms per frame and INT8 39 ms, with a p99 of 46 and 53 ms. FP32 takes 54 ms, more than the 50 ms between frames.
- **mAP** is measured on the 5,000 images of COCO val2017, only for cars, motorcycles, buses, and trucks.
- Speed and power are the median of three rounds.
- INT8 keeps the detection head in FP16. In tests with YOLOv8n this recovered most of the accuracy lost to quantization.

### On the street

COCO doesn't say how the detector does with this camera, so the engines are also compared on 110 frames of the street, with 127 vehicles. YOLOv8x drafted the labels and they were corrected by hand.

| Engine | Vehicles found | False detections | Right type | mAP50 |
|---|---|---|---|---|
| YOLOv8n 640 FP16 | 18% | 1 | 96% | 0.317 |
| YOLOv8s 960 FP32 | 51% | 2 | 92% | 0.490 |
| YOLOv8s 960 FP16 | 51% | 2 | 92% | 0.491 |
| YOLOv8s 960 INT8 | 46% | 2 | 93% | 0.481 |

- **Vehicles found** counts each frame on its own, at a confidence of 0.50. A vehicle crosses the view in dozens of frames, so it has many chances to be seen.
- The view is hard: the camera looks through a window with an insect screen, against the morning sun, and signs hide part of the road.
- YOLOv8n at 640x640 was the first choice. It is faster, but on this street it finds only 18% of the vehicles in each frame.

The pipeline uses YOLOv8s in FP16: it has the accuracy of FP32 in half the model time, and it is the only one that stays under 50 ms at the p99. INT8 uses 2 W less, but it finds fewer vehicles and some frames take too long.

## Layout

The pipeline is written in C++ and runs on the Jetson. Python is only used on the workstation to prepare the model.

| Path | Contents |
|---|---|
| `include/traffic/`, `src/` | Pipeline library (C++20) |
| `apps/` | Executables |
| `tests/` | GoogleTest unit tests |
| `tools/` | Model preparation, labeling, and benchmark |
| `configs/` | YAML configuration |
| `deploy/` | Raspberry Pi services: MQTT broker, database, and dashboard |
| `docs/` | Architecture diagram |
| `results/` | Benchmark results |

## Build and test

Requires CMake 3.24+, a C++20 compiler, OpenCV 4 with FFmpeg support, and libmosquitto (`sudo apt install libopencv-dev libmosquitto-dev` on Ubuntu). CMake downloads yaml-cpp and GoogleTest if they are not installed.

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

`detection.zone` is the part of the image to watch, as a list of `[x, y]` corners between 0 and 1. A vehicle counts if the bottom of its box is inside. Leave it empty to use the whole image:

```yaml
  zone: [[0.0, 0.4], [1.0, 0.5], [1.0, 0.8], [0.0, 0.7]]
```

Each vehicle keeps the same number while it crosses the view. The `tracking` section controls how:

- `start_confidence`: a detection needs this confidence to become a new vehicle. Weaker ones, down to `detection.confidence_threshold`, only help to follow a vehicle already found.
- `max_distance`: how far from its expected position a vehicle can appear, in standard deviations.
- `max_lost_seconds`: how long to remember a vehicle that is out of sight, for example behind a sign.

A vehicle also needs a detection above `start_confidence` every two seconds. Without this rule, a reflection in the window that looked a bit like a car absorbed the real cars that passed by it.

`counting.line` is a vertical line, as a fraction of the image width. Each vehicle counts once, when its center crosses the line from left to right. Put it where vehicles are easy to see:

```yaml
counting:
  line: 0.72
```

The type is decided with every frame up to the line. The detector often takes a pickup for a car but almost never the opposite, so 30% of the votes are enough for a truck, a bus, or a motorcycle. Pickups and cargo vans count as trucks.

The pipeline prints each vehicle when it leaves the view, or five seconds after the line if it stops there. The time is when it crossed the line:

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

With a video file, the time is the position in the video. The last line shows how long a frame takes, how many vehicles it has counted, and how many images arrived broken. When the output goes to a file, that line becomes a row about once a minute.

A camera on WiFi drops part of the video when the signal is weak. A few broken images don't matter, because each vehicle is seen in dozens of them. Set `OPENCV_FFMPEG_DEBUG=1` to read the errors of the decoder.

The speed needs the `road` section, described in [Measure the road](#measure-the-road). Without it, when a vehicle is hard to see, or when the result is below 2 mph or above 100 mph, the pipeline prints `no speed`. The color works the same way with the `color` section, described in [Set the color](#set-the-color).

On WiFi some frames arrive up to a second late and with the wrong time. The pipeline evens out the times using the frame rate: it looks eight frames ahead to tell late video, which catches up, from lost video, which doesn't. Sometimes the stream reports a wrong frame rate, so set `source.fps` to the one in the settings of the camera.

If the camera drops, the table shows it, the pipeline reconnects, and the clock keeps going.

## Measure the road

To turn pixels into meters, the lane dashes work as a ruler. In the United States most are 10 ft long with gaps of 30 ft (3.048 and 9.144 m), but check yours. Write down the pixel where each dash starts and ends in `configs/road.local.yaml`, which Git ignores:

```yaml
image: [2880, 1616]
dash: 3.048
gap: 9.144
lines:
  - [[[90, 800], [210, 820]], [[760, 900], [1000, 930]], [[1860, 1000], [2120, 1010]]]
  - [[null, [40, 860]], [[590, 960], [850, 1000]], [[1860, 1090], [2160, 1100]]]
```

- Start with the line farthest from the camera, and list its dashes in the direction of traffic.
- Every line starts with the dash of the same column. Use `null` for an end outside the image.

Then run this on the workstation and paste the result into `configs/config.local.yaml`:

```bash
uv run tools/calibrate_road.py
```

It finds the curve of the lens and the position of the camera, and corrects for the sides of the vehicle that the camera sees at an angle. Repeat it if the camera moves.

The speed is an average over the last three seconds before the line. On ten vehicles of a known model, the length measured this way was 4% short on average. The speed has not been checked yet with a car of known speed.

## Set the color

The colors are black, gray, white, red, and blue. Silver and beige count as gray. Add this to `configs/config.local.yaml`:

```yaml
color:
  black: 4.2
  white: 7.4
```

Both limits are the light that comes from the side of the vehicle, where 100 is a fully white pixel. Below `black` it is black, above `white` it is white, and gray in between. Red and blue need a clear tint.

A window adds its own light to the image, so a black car can look gray. The pipeline learns this haze from the darkest value of each point of the image and subtracts it. The haze can drop at once but takes about ten minutes to rise, so the first vehicles after the start are less reliable.

It was checked by eye on three clips of five minutes from a sunny day, one in the morning and two at noon. With the limits taken from the other two clips, 88 of 104 vehicles got the right color. Only eight were red and three blue, vehicles with a doubtful color were left out, and it has not been tried on cloudy days or at dusk. The limits may need a change if the light is very different.

## Send the data

With an `mqtt` section, the pipeline also sends each vehicle to a Raspberry Pi, which stores it and shows it on a dashboard. Only live streams are sent, and never video:

```json
{"id":"1767032881250-000007","time":1767032901500,"type":"car","color":"white","speed_mph":31.3}
```

`time` is in milliseconds since 1970. `color` and `speed_mph` are left out when they are unknown.

Each vehicle is first saved in `output/outbox` and deleted when the broker confirms it. If the network or the Raspberry Pi goes down, the table shows how many are unsent, and they are sent when it comes back, even after a restart. The database ignores a vehicle that arrives twice.

The Raspberry Pi runs [Mosquitto](https://mosquitto.org) as the broker, [Telegraf](https://www.influxdata.com/time-series-platform/telegraf/) to move the messages to PostgreSQL, and [Grafana](https://grafana.com) for the dashboard. Everything in `deploy/` is configuration. On the Raspberry Pi, with Docker installed:

```bash
cd deploy
./setup.sh
docker compose up -d
```

`setup.sh` creates random passwords in `deploy/.env`, which Git ignores. Copy `MQTT_JETSON_PASSWORD` to `configs/config.local.yaml` on the Jetson:

```yaml
mqtt:
  host: raspberrypi
  port: 1883
  user: jetson
  password: "..."
```

The messages are not encrypted, so don't open port 1883 to the internet. Here the Jetson reaches the Raspberry Pi through a VPN, and the firewall blocks the port for the rest of the network.

`deploy/` doesn't start Grafana. To add the dashboard to one that already runs on the same Raspberry Pi, copy these files to its provisioning folder and restart it:

| File | Destination |
|---|---|
| `deploy/grafana/datasource.yaml` | `datasources/traffic.yaml` |
| `deploy/grafana/traffic.json` | `dashboards/traffic.json` |
| The value of `GRAFANA_DB_PASSWORD`, without a line break at the end | `traffic-password` |

## Export the model

On the workstation, with [uv](https://docs.astral.sh/uv/) installed:

```bash
uv run tools/export_onnx.py
```

This writes `models/yolov8s-960.onnx`. To make the FP16 and INT8 versions with [ModelOpt](https://github.com/NVIDIA/Model-Optimizer), download the COCO images (about 1 GB) and run:

```bash
uv run tools/download_coco.py
uv run tools/quantize.py
```

## Build the engine

Copy the ONNX files to `models/` on the Jetson and run there:

```bash
for name in yolov8s-960 yolov8s-960-fp16 yolov8s-960-int8; do
  trtexec --onnx=models/$name.onnx --saveEngine=models/$name.engine --skipInference
done
```

Each one takes about four minutes. The pipeline only needs the FP16 engine, the other two are for the benchmark. An engine only works on the same kind of GPU and TensorRT version that built it.

## Repeat the benchmark

Copy `datasets/coco/val2017` to the Jetson and run there, with any image from the camera:

```bash
tools/benchmark.sh image.jpg
```

Then copy `output/benchmark` to the workstation and make the table:

```bash
uv run tools/report.py
```

For the street table, record frames from the camera on the workstation, draft the labels, and correct them:

```bash
uv run tools/record_frames.py --minutes 15 --every 1
uv run tools/draft_labels.py
uv run tools/review_labels.py
```

Only the vehicles inside `detection.zone` are labeled. Then copy `datasets/street/frames` to the Jetson and run there:

```bash
mkdir -p output/street
for name in yolov8s-960 yolov8s-960-fp16 yolov8s-960-int8; do
  ./build/evaluate models/$name.engine datasets/street/frames output/street/$name.json
done
```

Copy `output/street` to the workstation and make the table with `uv run tools/report_street.py`.

## License

[MIT](LICENSE)
