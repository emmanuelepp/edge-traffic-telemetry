# /// script
# requires-python = ">=3.12"
# dependencies = ["numpy", "pycocotools>=2.0.8"]
# ///
"""Turn the files made on the Jetson into the benchmark table.

Run it from the project root:

    uv run tools/report.py
"""

import argparse
import contextlib
import io
import json
from pathlib import Path
from statistics import median

import numpy as np
from pycocotools.coco import COCO
from pycocotools.cocoeval import COCOeval

ANNOTATIONS = Path("datasets/coco/annotations/instances_val2017.json")
COCO_IDS = {2: 3, 3: 4, 5: 6, 7: 8}
TYPES = {3: "car", 4: "motorcycle", 6: "bus", 8: "truck"}
PRECISIONS = {"yolov8s-960": "FP32", "yolov8s-960-fp16": "FP16", "yolov8s-960-int8": "INT8"}


def measure_accuracy(truth: COCO, path: Path) -> dict[str, float]:
    detections = [
        {
            "image_id": int(item["image"]),
            "category_id": COCO_IDS[item["class_id"]],
            "bbox": item["box"],
            "score": item["confidence"],
        }
        for item in json.loads(path.read_text())
    ]
    with contextlib.redirect_stdout(io.StringIO()):
        evaluation = COCOeval(truth, truth.loadRes(detections), "bbox")
        evaluation.params.catIds = list(TYPES)
        evaluation.evaluate()
        evaluation.accumulate()
        evaluation.summarize()

    precision = evaluation.eval["precision"][:, :, :, 0, 2]
    accuracy = {"map": float(evaluation.stats[0]), "map50": float(evaluation.stats[1])}
    for index, name in enumerate(TYPES.values()):
        values = precision[:, :, index]
        accuracy[name] = float(np.mean(values[values > -1]))
    return accuracy


def summarize_rounds(rounds: list[dict]) -> dict[str, dict[str, float]]:
    return {
        section: {key: median(item[section][key] for item in rounds) for key in rounds[0][section]}
        for section in ("model", "detector", "detector_20fps")
    }


def make_table(results: dict[str, dict]) -> str:
    header = (
        "| Precision | Model p50 | Model p99 | Detector p50 | Detector p99 | Power at 20 FPS "
        "| Energy per inference | mAP50-95 | mAP50 |"
    )
    rows = [header, "|---" * 9 + "|"]
    for name, result in results.items():
        model, detector, paced = (
            result["speed"][section] for section in ("model", "detector", "detector_20fps")
        )
        rows.append(
            f"| {name} | {model['median_ms']:.2f} ms | {model['p99_ms']:.2f} ms "
            f"| {detector['median_ms']:.1f} ms | {detector['p99_ms']:.1f} ms "
            f"| {paced['watts']:.1f} W | {model['watts'] * model['median_ms']:.0f} mJ "
            f"| {result['accuracy']['map']:.3f} | {result['accuracy']['map50']:.3f} |"
        )
    return "\n".join(rows)


def make_type_table(results: dict[str, dict]) -> str:
    rows = ["| Precision | " + " | ".join(TYPES.values()) + " |", "|---" * (len(TYPES) + 1) + "|"]
    for name, result in results.items():
        values = " | ".join(f"{result['accuracy'][vehicle]:.3f}" for vehicle in TYPES.values())
        rows.append(f"| {name} | {values} |")
    return "\n".join(rows)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--input", type=Path, default=Path("output/benchmark"))
    parser.add_argument("--output", type=Path, default=Path("results"))
    args = parser.parse_args()

    lines = (args.input / "speed.jsonl").read_text().splitlines()
    rounds = [json.loads(line) for line in lines]
    with contextlib.redirect_stdout(io.StringIO()):
        truth = COCO(str(ANNOTATIONS))

    results = {}
    for engine, name in PRECISIONS.items():
        results[name] = {
            "speed": summarize_rounds([item for item in rounds if item["engine"] == engine]),
            "accuracy": measure_accuracy(truth, args.input / f"{engine}.json"),
        }

    args.output.mkdir(exist_ok=True)
    (args.output / "benchmark.json").write_text(json.dumps(results, indent=2) + "\n")
    print(make_table(results))
    print()
    print(make_type_table(results))


if __name__ == "__main__":
    main()
