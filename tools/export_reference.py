"""Save the boxes Ultralytics finds in a few frames, to compare them with the C++ code.

Run it from the project root:

    uv run tools/export_reference.py
"""

from ultralytics.utils.ops import scale_boxes
from ultralytics.utils.nms import non_max_suppression
from ultralytics.data.augment import LetterBox
from ultralytics import YOLO
import yaml
import torch
import cv2
import json
from pathlib import Path

FRAMES = (100, 650, 1300)
IOU_THRESHOLD = 0.7
MIN_CONFIDENCE = 0.3
OUTPUT = Path("tests/reference/boxes.json")


def read_frame(video: str, index: int):
    capture = cv2.VideoCapture(video)
    capture.set(cv2.CAP_PROP_POS_FRAMES, index)
    ok, image = capture.read()
    if not ok:
        raise RuntimeError(f"Cannot read frame {index}")
    return image


def run_model(model, image, imgsz: int) -> torch.Tensor:
    square = LetterBox((imgsz, imgsz), auto=False)(image=image)
    tensor = torch.from_numpy(
        square[..., ::-1].copy()).permute(2, 0, 1)[None] / 255
    with torch.no_grad():
        output = model(tensor)[0]
    confidence = output[0, 4:].amax(0)
    return output[:, :, confidence > MIN_CONFIDENCE].round(decimals=4)


def main() -> None:
    config = yaml.safe_load(Path("configs/config.yaml").read_text())
    detection = config["detection"]
    imgsz = detection["imgsz"]
    model = YOLO(detection["model"]).model.eval()

    frames = []
    for index in FRAMES:
        image = read_frame(config["source"]["uri"], index)
        height, width = image.shape[:2]
        output = run_model(model, image, imgsz)
        candidates = output.flatten().tolist()

        boxes = non_max_suppression(
            output,
            detection["confidence_threshold"],
            IOU_THRESHOLD,
            classes=detection["classes"],
            agnostic=True,
        )[0]
        boxes[:, :4] = scale_boxes(
            (imgsz, imgsz), boxes[:, :4], (height, width))
        print(
            f"frame {index}: {output.shape[2]} candidates, {len(boxes)} boxes")

        frames.append(
            {
                "width": width,
                "height": height,
                "output": [round(value, 4) for value in candidates],
                "boxes": [[round(value, 4) for value in box] for box in boxes.tolist()],
            }
        )

    reference = {
        "imgsz": imgsz,
        "confidence_threshold": detection["confidence_threshold"],
        "iou_threshold": IOU_THRESHOLD,
        "classes": detection["classes"],
        "frames": frames,
    }
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    OUTPUT.write_text(json.dumps(reference) + "\n")
    print(f"{OUTPUT}  {OUTPUT.stat().st_size / 1e3:.0f} KB")


if __name__ == "__main__":
    main()
