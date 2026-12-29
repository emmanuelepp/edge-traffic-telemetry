# /// script
# requires-python = ">=3.12,<3.13"
# dependencies = [
#     "nvidia-modelopt[onnx]==0.49.0",
#     "opencv-python-headless>=4.10",
#     "torch",
# ]
# [tool.uv.sources]
# torch = { index = "pytorch-cpu" }
# [[tool.uv.index]]
# name = "pytorch-cpu"
# url = "https://download.pytorch.org/whl/cpu"
# explicit = true
# ///
"""Make the FP16 and INT8 versions of the FP32 model with ModelOpt."""

import argparse
import random
from pathlib import Path

import cv2
import numpy as np
import onnx
from modelopt.onnx.autocast import convert_to_mixed_precision
from modelopt.onnx.quantization import quantize

DETECTION_HEAD = r"/model.22/.*"


def load_image(path: Path, size: int) -> np.ndarray:
    image = cv2.imread(str(path))
    scale = min(size / image.shape[1], size / image.shape[0])
    width, height = round(image.shape[1] * scale), round(image.shape[0] * scale)
    left, top = (size - width) // 2, (size - height) // 2
    square = np.full((size, size, 3), 114, dtype=np.uint8)
    square[top : top + height, left : left + width] = cv2.resize(image, (width, height))
    return square[..., ::-1].transpose(2, 0, 1).astype(np.float32) / 255


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--model", type=Path, default=Path("models/yolov8s-960.onnx"))
    parser.add_argument("--images", type=Path, default=Path("datasets/coco/calibration"))
    parser.add_argument("--count", type=int, default=128)
    parser.add_argument("--method", choices=("entropy", "max"), default="entropy")
    args = parser.parse_args()

    graph_input = onnx.load(args.model).graph.input[0]
    size = graph_input.type.tensor_type.shape.dim[2].dim_value

    fp16 = args.model.with_name(f"{args.model.stem}-fp16.onnx")
    onnx.save(convert_to_mixed_precision(str(args.model), keep_io_types=True), fp16)
    print(fp16)

    paths = sorted(args.images.glob("*.jpg"))
    if not paths:
        print(f"No images in {args.images}, skipping INT8")
        return
    paths = random.Random(0).sample(paths, min(args.count, len(paths)))
    calibration = np.stack([load_image(path, size) for path in paths])

    int8 = args.model.with_name(f"{args.model.stem}-int8.onnx")
    quantize(
        str(args.model),
        quantize_mode="int8",
        calibration_data={graph_input.name: calibration},
        calibration_method=args.method,
        calibration_eps=["cpu"],
        high_precision_dtype="fp16",
        nodes_to_exclude=[DETECTION_HEAD],
        output_path=str(int8),
    )
    print(f"{int8}  calibrated with {len(paths)} images")


if __name__ == "__main__":
    main()
