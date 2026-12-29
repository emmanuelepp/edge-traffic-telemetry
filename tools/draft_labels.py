"""Pick street frames and draft their labels with a large model, to correct them by hand.

Run it from the project root:

    uv run tools/draft_labels.py
"""

import argparse
import json
from pathlib import Path

import cv2
import numpy as np
import yaml
from ultralytics import YOLO

CATEGORIES = {2: "car", 3: "motorcycle", 5: "bus", 7: "truck"}
WHOLE_IMAGE = [[0, 0], [1, 0], [1, 1], [0, 1]]


def is_on_road(box: list[float], zone: list[list[float]], width: int, height: int) -> bool:
    x, y, box_width, box_height = box
    road = np.array([(px * width, py * height) for px, py in zone], dtype=np.float32)
    return cv2.pointPolygonTest(road, (x + box_width / 2, y + box_height), False) >= 0


def find_vehicles(
    model: YOLO, path: Path, confidence: float, zone: list[list[float]]
) -> tuple[tuple[int, int], list[dict]]:
    result = model.predict(
        str(path),
        imgsz=1280,
        conf=confidence,
        iou=0.6,
        classes=list(CATEGORIES),
        agnostic_nms=True,
        verbose=False,
    )[0]
    height, width = result.orig_shape
    vehicles = []
    for (x1, y1, x2, y2), class_id in zip(result.boxes.xyxy.tolist(), result.boxes.cls.tolist()):
        box = [round(value, 1) for value in (x1, y1, x2 - x1, y2 - y1)]
        if is_on_road(box, zone, width, height):
            vehicles.append({"class_id": int(class_id), "box": box})
    return (width, height), vehicles


def pick_evenly(items: list, count: int) -> list:
    if len(items) <= count:
        return items
    return [items[index] for index in np.linspace(0, len(items) - 1, count).round().astype(int)]


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--config", default="configs/config.local.yaml")
    parser.add_argument("--images", type=Path, default=Path("datasets/street/frames"))
    parser.add_argument("--output", type=Path, default=Path("datasets/street/labels.json"))
    parser.add_argument("--model", default="models/yolov8x.pt")
    parser.add_argument("--confidence", type=float, default=0.2)
    parser.add_argument("--count", type=int, default=120, help="frames with vehicles")
    parser.add_argument("--empty", type=int, default=15, help="frames without vehicles")
    args = parser.parse_args()
    if args.output.exists():
        parser.error(f"{args.output} already exists, move it first to keep your corrections")

    zone = yaml.safe_load(Path(args.config).read_text())["detection"].get("zone") or WHOLE_IMAGE
    model = YOLO(args.model)
    frames = []
    for path in sorted(args.images.glob("*.jpg")):
        size, vehicles = find_vehicles(model, path, args.confidence, zone)
        frames.append({"path": path, "size": size, "vehicles": vehicles})

    busy = pick_evenly([frame for frame in frames if frame["vehicles"]], args.count)
    empty = pick_evenly([frame for frame in frames if not frame["vehicles"]], args.empty)

    images, annotations = [], []
    for frame in sorted(busy + empty, key=lambda frame: frame["path"]):
        image_id = int(frame["path"].stem.replace("-", ""))
        width, height = frame["size"]
        images.append(
            {"id": image_id, "file_name": frame["path"].name, "width": width, "height": height}
        )
        for vehicle in frame["vehicles"]:
            annotations.append(
                {
                    "id": len(annotations) + 1,
                    "image_id": image_id,
                    "category_id": vehicle["class_id"],
                    "bbox": vehicle["box"],
                    "area": vehicle["box"][2] * vehicle["box"][3],
                    "iscrowd": 0,
                }
            )

    categories = [{"id": class_id, "name": name} for class_id, name in CATEGORIES.items()]
    labels = {
        "road": zone,
        "images": images,
        "annotations": annotations,
        "categories": categories,
    }
    args.output.write_text(json.dumps(labels, indent=1) + "\n")
    print(f"{len(images)} of {len(frames)} frames, {len(annotations)} vehicles in {args.output}")


if __name__ == "__main__":
    main()
