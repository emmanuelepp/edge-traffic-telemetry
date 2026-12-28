"""Download the COCO images used to calibrate INT8 and to measure accuracy.

Run it from the project root:

    uv run tools/download_coco.py
"""

import json
import random
import urllib.request
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

URL = "http://images.cocodataset.org"
OUTPUT = Path("datasets/coco")
VEHICLES = {"car", "motorcycle", "bus", "truck"}
CALIBRATION_IMAGES = 512


def download(url: str, path: Path) -> None:
    if path.exists():
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    partial = path.with_name(path.name + ".part")
    urllib.request.urlretrieve(url, partial)
    partial.rename(path)


def extract(archive: Path, members: list[str] | None = None) -> None:
    with zipfile.ZipFile(archive) as content:
        for member in members or content.namelist():
            if not (OUTPUT / member).exists():
                content.extract(member, OUTPUT)


def pick_calibration_images(annotations: Path) -> list[dict]:
    content = json.loads(annotations.read_text())
    vehicle_ids = {item["id"] for item in content["categories"] if item["name"] in VEHICLES}
    with_vehicles = {
        item["image_id"] for item in content["annotations"] if item["category_id"] in vehicle_ids
    }
    candidates = sorted(
        (image for image in content["images"] if image["id"] in with_vehicles),
        key=lambda image: image["id"],
    )
    return random.Random(0).sample(candidates, CALIBRATION_IMAGES)


def main() -> None:
    annotations = OUTPUT / "annotations_trainval2017.zip"
    images = OUTPUT / "val2017.zip"
    download(f"{URL}/annotations/{annotations.name}", annotations)
    download(f"{URL}/zips/{images.name}", images)
    extract(annotations, [f"annotations/instances_{split}2017.json" for split in ("train", "val")])
    extract(images)

    selected = pick_calibration_images(OUTPUT / "annotations/instances_train2017.json")
    with ThreadPoolExecutor(max_workers=16) as pool:
        for image in selected:
            name = image["file_name"]
            pool.submit(download, f"{URL}/train2017/{name}", OUTPUT / "calibration" / name)

    print(f"{len(list((OUTPUT / 'val2017').glob('*.jpg')))} images to measure accuracy")
    print(f"{len(list((OUTPUT / 'calibration').glob('*.jpg')))} images to calibrate")


if __name__ == "__main__":
    main()
