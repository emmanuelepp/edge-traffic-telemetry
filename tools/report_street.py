# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "opencv-python-headless>=4.10", "pycocotools>=2.0.8"]
# ///
"""Compare the engines with the labeled street frames.

Run it from the project root:

    uv run tools/report_street.py
"""

import argparse
import contextlib
import io
import json
from collections import defaultdict
from pathlib import Path

import cv2
import numpy as np
from pycocotools.coco import COCO
from pycocotools.cocoeval import COCOeval

ENGINES = {
    "yolov8n-640-fp16": "YOLOv8n 640 FP16",
    "yolov8s-960": "YOLOv8s 960 FP32",
    "yolov8s-960-fp16": "YOLOv8s 960 FP16",
    "yolov8s-960-int8": "YOLOv8s 960 INT8",
}
MIN_IOU = 0.5


def load_detections(path: Path, labels: dict) -> list[dict]:
    sizes = {image["id"]: (image["width"], image["height"]) for image in labels["images"]}
    detections = []
    for item in json.loads(path.read_text()):
        image_id = int(item["image"].replace("-", ""))
        if image_id not in sizes:
            continue
        road = np.array(labels["road"], dtype=np.float32) * np.float32(sizes[image_id])
        x, y, width, height = item["box"]
        if cv2.pointPolygonTest(road, (x + width / 2, y + height), False) >= 0:
            detections.append(
                {
                    "image_id": image_id,
                    "category_id": item["class_id"],
                    "bbox": item["box"],
                    "score": item["confidence"],
                }
            )
    return detections


def iou(first: list[float], second: list[float]) -> float:
    left, top = max(first[0], second[0]), max(first[1], second[1])
    right = min(first[0] + first[2], second[0] + second[2])
    bottom = min(first[1] + first[3], second[1] + second[3])
    shared = max(0.0, right - left) * max(0.0, bottom - top)
    return shared / (first[2] * first[3] + second[2] * second[3] - shared)


def count_matches(labels: dict, detections: list[dict], confidence: float) -> dict[str, float]:
    pending = defaultdict(list)
    for vehicle in labels["annotations"]:
        pending[vehicle["image_id"]].append(vehicle)

    accepted = [item for item in detections if item["score"] >= confidence]
    found = right_type = 0
    for item in sorted(accepted, key=lambda item: -item["score"]):
        vehicles = pending[item["image_id"]]
        best = max(vehicles, key=lambda v: iou(item["bbox"], v["bbox"]), default=None)
        if best and iou(item["bbox"], best["bbox"]) >= MIN_IOU:
            vehicles.remove(best)
            found += 1
            right_type += best["category_id"] == item["category_id"]
    return {
        "found": found / len(labels["annotations"]),
        "false": len(accepted) - found,
        "right_type": right_type / max(found, 1),
    }


def measure_map50(truth: COCO, detections: list[dict]) -> float:
    with contextlib.redirect_stdout(io.StringIO()):
        evaluation = COCOeval(truth, truth.loadRes(detections), "bbox")
        evaluation.evaluate()
        evaluation.accumulate()
        evaluation.summarize()
    return float(evaluation.stats[1])


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--labels", type=Path, default=Path("datasets/street/labels.json"))
    parser.add_argument("--input", type=Path, default=Path("output/street"))
    parser.add_argument("--output", type=Path, default=Path("results/street.json"))
    parser.add_argument("--confidence", type=float, default=0.5)
    args = parser.parse_args()

    labels = json.loads(args.labels.read_text())
    with contextlib.redirect_stdout(io.StringIO()):
        truth = COCO(str(args.labels))

    results = {}
    for engine, name in ENGINES.items():
        path = args.input / f"{engine}.json"
        if not path.exists():
            continue
        detections = load_detections(path, labels)
        results[name] = count_matches(labels, detections, args.confidence)
        results[name]["map50"] = measure_map50(truth, detections)

    summary = {
        "images": len(labels["images"]),
        "vehicles": len(labels["annotations"]),
        "confidence": args.confidence,
        "results": results,
    }
    args.output.write_text(json.dumps(summary, indent=2) + "\n")

    print(f"{summary['images']} images, {summary['vehicles']} vehicles")
    print("| Engine | Vehicles found | False detections | Right type | mAP50 |")
    print("|---" * 5 + "|")
    for name, result in results.items():
        print(
            f"| {name} | {result['found']:.0%} | {result['false']} "
            f"| {result['right_type']:.0%} | {result['map50']:.3f} |"
        )


if __name__ == "__main__":
    main()
