"""Save frames from the camera for the calibration and test sets.

Run it from the project root:

    uv run tools/record_frames.py --minutes 20 --every 2
"""

import argparse
import time
from datetime import datetime
from pathlib import Path

import cv2
import yaml


def record(uri: str, output: Path, minutes: float, every: float) -> int:
    output.mkdir(parents=True, exist_ok=True)
    capture = cv2.VideoCapture(uri, cv2.CAP_FFMPEG)
    end = time.monotonic() + minutes * 60
    next_save = 0.0
    saved = 0
    while time.monotonic() < end:
        ok, image = capture.read()
        if not ok:
            capture.release()
            time.sleep(2)
            capture = cv2.VideoCapture(uri, cv2.CAP_FFMPEG)
            continue
        if time.monotonic() < next_save:
            continue
        next_save = time.monotonic() + every
        name = datetime.now().strftime("%Y%m%d-%H%M%S-%f")[:-3]
        cv2.imwrite(str(output / f"{name}.jpg"), image, [cv2.IMWRITE_JPEG_QUALITY, 95])
        saved += 1
    return saved


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--config", default="configs/config.local.yaml")
    parser.add_argument("--output", type=Path, default=Path("datasets/street/frames"))
    parser.add_argument("--minutes", type=float, default=20)
    parser.add_argument("--every", type=float, default=2, help="seconds between frames")
    args = parser.parse_args()

    uri = yaml.safe_load(Path(args.config).read_text())["source"]["uri"]
    saved = record(uri, args.output, args.minutes, args.every)
    print(f"{saved} frames in {args.output}")


if __name__ == "__main__":
    main()
