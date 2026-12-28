"""Export the YOLO model to ONNX for TensorRT.

Run it from the project root:

    uv run tools/export_onnx.py

The output is FP32. TensorRT 11 reads the precision from the ONNX file, so the FP16 and
INT8 versions are made from this one.
"""

import argparse
import os
from pathlib import Path

# Set before importing ultralytics, or it pip-installs missing packages
os.environ.setdefault("YOLO_AUTOINSTALL", "false")

import onnx
import yaml
from onnxsim import simplify
from ultralytics import YOLO

OPSET = 17


def export(weights: Path, imgsz: int) -> Path:
    weights.parent.mkdir(parents=True, exist_ok=True)
    # simplify=False because onnxsim does it below
    exported = YOLO(str(weights)).export(
        format="onnx", imgsz=imgsz, opset=OPSET, batch=1, dynamic=False, simplify=False, device="cpu"
    )

    model, ok = simplify(onnx.load(exported))
    if not ok:
        raise RuntimeError("onnxsim could not validate the simplified graph")
    onnx.checker.check_model(model)

    output = weights.with_name(f"{weights.stem}-{imgsz}.onnx")
    onnx.save(model, output)
    Path(exported).unlink()
    return output


def describe(path: Path) -> None:
    model = onnx.load(path)
    opset = next(o.version for o in model.opset_import if o.domain in ("", "ai.onnx"))
    print(f"\n{path}  {path.stat().st_size / 1e6:.1f} MB  opset {opset}  {len(model.graph.node)} nodes")
    for kind, tensors in (("input", model.graph.input), ("output", model.graph.output)):
        for t in tensors:
            shape = [d.dim_value or d.dim_param for d in t.type.tensor_type.shape.dim]
            print(f"  {kind:<6} {t.name} {shape}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--config", default="configs/config.yaml")
    args = parser.parse_args()

    detection = yaml.safe_load(Path(args.config).read_text())["detection"]
    describe(export(Path(detection["model"]), detection["imgsz"]))


if __name__ == "__main__":
    main()
