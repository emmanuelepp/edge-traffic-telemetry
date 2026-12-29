"""Correct the drafted labels in a window.

Run it from the project root:

    uv run tools/review_labels.py

Keys: space next, a back, x delete the box under the mouse, q save and quit.
1 car, 2 motorcycle, 3 bus, 4 truck change the box under the mouse.
Drag with the left button to add a box.
"""

import argparse
import json
from pathlib import Path

import cv2

WINDOW = "review labels"
KEYS = {ord("1"): 2, ord("2"): 3, ord("3"): 5, ord("4"): 7}
COLORS = {2: (0, 220, 0), 3: (255, 0, 255), 5: (0, 220, 255), 7: (60, 60, 255)}
MIN_SIDE = 12
HELP = "space next   a back   x delete   1 car   2 motorcycle   3 bus   4 truck   drag add   q save"


def is_open(window: str) -> bool:
    try:
        return cv2.getWindowProperty(window, cv2.WND_PROP_VISIBLE) >= 1
    except cv2.error:
        return False


class Reviewer:
    def __init__(self, labels_path: Path, images_path: Path, width: int):
        self.labels_path = labels_path
        self.images_path = images_path
        self.width = width
        self.labels = json.loads(labels_path.read_text())
        self.names = {item["id"]: item["name"] for item in self.labels["categories"]}
        self.images = self.labels["images"]
        pending = (index for index, image in enumerate(self.images) if not image.get("reviewed"))
        self.position = next(pending, 0)
        self.mouse = (0.0, 0.0)
        self.drag_start = None
        self.load()

    def load(self) -> None:
        image = self.images[self.position]
        self.scale = self.width / image["width"]
        full = cv2.imread(str(self.images_path / image["file_name"]))
        size = (self.width, round(image["height"] * self.scale))
        self.picture = cv2.resize(full, size, interpolation=cv2.INTER_AREA)
        self.drag_start = None

    def boxes(self) -> list[dict]:
        image_id = self.images[self.position]["id"]
        return [item for item in self.labels["annotations"] if item["image_id"] == image_id]

    def box_under_mouse(self) -> dict | None:
        mouse_x, mouse_y = self.mouse
        found = [
            item
            for item in self.boxes()
            if 0 <= mouse_x - item["bbox"][0] <= item["bbox"][2]
            and 0 <= mouse_y - item["bbox"][1] <= item["bbox"][3]
        ]
        return min(found, key=lambda item: item["area"], default=None)

    def add_box(self, start: tuple[float, float], end: tuple[float, float]) -> None:
        image = self.images[self.position]
        left, right = sorted(min(max(point[0], 0), image["width"]) for point in (start, end))
        top, bottom = sorted(min(max(point[1], 0), image["height"]) for point in (start, end))
        width, height = right - left, bottom - top
        if min(width, height) < MIN_SIDE:
            return
        last_id = max((item["id"] for item in self.labels["annotations"]), default=0)
        self.labels["annotations"].append(
            {
                "id": last_id + 1,
                "image_id": image["id"],
                "category_id": 2,
                "bbox": [round(value, 1) for value in (left, top, width, height)],
                "area": width * height,
                "iscrowd": 0,
            }
        )

    def on_mouse(self, event: int, x: int, y: int, *_) -> None:
        self.mouse = (x / self.scale, y / self.scale)
        if event == cv2.EVENT_LBUTTONDOWN:
            self.drag_start = self.mouse
        elif event == cv2.EVENT_LBUTTONUP and self.drag_start:
            self.add_box(self.drag_start, self.mouse)
            self.drag_start = None

    def on_key(self, key: int) -> bool:
        selected = self.box_under_mouse()
        if key == ord(" "):
            self.images[self.position]["reviewed"] = True
            self.save()
            if self.position + 1 == len(self.images):
                return False
            self.position += 1
            self.load()
        elif key == ord("a") and self.position > 0:
            self.position -= 1
            self.load()
        elif key == ord("x") and selected:
            self.labels["annotations"].remove(selected)
        elif key in KEYS and selected:
            selected["category_id"] = KEYS[key]
        elif key == ord("q"):
            self.save()
            return False
        return True

    def save(self) -> None:
        temporary = self.labels_path.with_suffix(".tmp")
        temporary.write_text(json.dumps(self.labels, indent=1) + "\n")
        temporary.replace(self.labels_path)

    def draw(self):
        view = self.picture.copy()
        selected = self.box_under_mouse()
        for item in self.boxes():
            x, y, width, height = (round(value * self.scale) for value in item["bbox"])
            color = COLORS[item["category_id"]]
            thickness = 3 if item is selected else 1
            cv2.rectangle(view, (x, y), (x + width, y + height), color, thickness)
            name = self.names[item["category_id"]]
            cv2.putText(view, name, (x, y - 5), cv2.FONT_HERSHEY_SIMPLEX, 0.6, color, 2)
        if self.drag_start:
            corners = [
                (round(x * self.scale), round(y * self.scale))
                for x, y in (self.drag_start, self.mouse)
            ]
            cv2.rectangle(view, *corners, (255, 255, 255), 1)
        done = sum(bool(image.get("reviewed")) for image in self.images)
        text = f"{self.position + 1}/{len(self.images)}  reviewed {done}"
        for line, y in ((text, 60), (HELP, view.shape[0] - 15)):
            cv2.putText(view, line, (10, y), cv2.FONT_HERSHEY_SIMPLEX, 0.8, (0, 0, 0), 5)
            cv2.putText(view, line, (10, y), cv2.FONT_HERSHEY_SIMPLEX, 0.8, (255, 255, 255), 2)
        return view

    def run(self) -> None:
        cv2.namedWindow(WINDOW, cv2.WINDOW_AUTOSIZE | cv2.WINDOW_GUI_NORMAL)
        cv2.setMouseCallback(WINDOW, self.on_mouse)
        running = True
        while running:
            cv2.imshow(WINDOW, self.draw())
            key = cv2.waitKey(20) & 0xFF
            if key != 0xFF:
                running = self.on_key(key)
            running = running and is_open(WINDOW)
        self.save()
        cv2.destroyAllWindows()


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--labels", type=Path, default=Path("datasets/street/labels.json"))
    parser.add_argument("--images", type=Path, default=Path("datasets/street/frames"))
    parser.add_argument("--width", type=int, default=1800)
    args = parser.parse_args()
    Reviewer(args.labels, args.images, args.width).run()


if __name__ == "__main__":
    main()
