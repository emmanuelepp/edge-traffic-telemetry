# Benchmark

YOLOv8s at 960x960 on the Jetson Orin Nano, with TensorRT 11.4.1 in the MAXN_SUPER power mode. Speed and power are the median of three rounds.

| Precision | Model p50 | Model p99 | Detector p50 | Detector p99 | Power at 20 FPS | Energy per inference | mAP50-95 | mAP50 |
|---|---|---|---|---|---|---|---|---|
| FP32 | 31.59 ms | 32.11 ms | 52.6 ms | 54.3 ms | 15.2 W | 633 mJ | 0.468 | 0.678 |
| FP16 | 15.66 ms | 16.17 ms | 31.5 ms | 34.1 ms | 10.1 W | 305 mJ | 0.467 | 0.678 |
| INT8 | 10.90 ms | 12.75 ms | 27.7 ms | 30.4 ms | 7.9 W | 182 mJ | 0.458 | 0.671 |

- **Model** is only the network. **Detector** adds preparing a 2880x1616 frame and removing repeated boxes. Both run back to back.
- **Power** is the whole board while it detects at 20 FPS. **Energy** uses the power measured while the network runs back to back.
- At 20 FPS the GPU lowers its clocks to save power, so each frame takes longer: 42 ms with FP16 (p99 of 46), 39 ms with INT8 (p99 of 53), and 54 ms with FP32.
- **mAP** is measured on the 5,000 images of COCO val2017, only for cars, motorcycles, buses, and trucks.
- INT8 keeps the last part of the network in FP16. In tests with YOLOv8n this recovered most of the accuracy lost.

## On the street

COCO doesn't say how the detector does with this camera, so it was also tested on 110 frames of the street, with 127 vehicles. YOLOv8x drafted the labels and they were corrected by hand.

| Engine | Vehicles found | False detections | Right type | mAP50 |
|---|---|---|---|---|
| YOLOv8n 640 FP16 | 18% | 1 | 96% | 0.317 |
| YOLOv8s 960 FP32 | 51% | 2 | 92% | 0.490 |
| YOLOv8s 960 FP16 | 51% | 2 | 92% | 0.491 |
| YOLOv8s 960 INT8 | 46% | 2 | 93% | 0.481 |

**Vehicles found** counts each frame on its own, at a confidence of 0.50. The view is hard: the camera looks through a window with an insect screen, against the morning sun, and signs hide part of the road.

YOLOv8n was the first choice because it is faster, but it misses too many vehicles here. Of the rest, FP16 is the only one that stays under 50 ms per frame at 20 FPS, even at the p99.

## Repeat it

On the PC, download the COCO images (about 1 GB) and make the three versions of the model:

```bash
uv run tools/export_onnx.py
uv run tools/download_coco.py
uv run tools/quantize.py
```

Copy the ONNX files to `models/` and the images to `datasets/coco/val2017` on the Jetson. Build the engines there and run the benchmark with any image from the camera:

```bash
for name in yolov8s-960 yolov8s-960-fp16 yolov8s-960-int8; do
  trtexec --onnx=models/$name.onnx --saveEngine=models/$name.engine --skipInference
done
tools/benchmark.sh image.jpg
```

Copy `output/benchmark` back to the PC and make the table:

```bash
uv run tools/report.py
```

For the street table, record frames on the PC, draft the labels, and correct them. Only vehicles inside `detection.zone` are labeled:

```bash
uv run tools/record_frames.py --minutes 15 --every 1
uv run tools/draft_labels.py
uv run tools/review_labels.py
```

Copy `datasets/street/frames` to the Jetson and run there:

```bash
mkdir -p output/street
for name in yolov8s-960 yolov8s-960-fp16 yolov8s-960-int8; do
  ./build/evaluate models/$name.engine datasets/street/frames output/street/$name.json
done
```

Copy `output/street` back to the PC and make the table with `uv run tools/report_street.py`.
