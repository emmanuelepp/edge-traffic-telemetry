#!/usr/bin/env bash
set -euo pipefail

if [ $# -ne 1 ]; then
  echo "usage: tools/benchmark.sh IMAGE" >&2
  exit 1
fi

engines=(yolov8n-640 yolov8n-640-fp16 yolov8n-640-int8)
output=output/benchmark

mkdir -p "$output"
: > "$output/speed.jsonl"
for _ in 1 2 3; do
  for engine in "${engines[@]}"; do
    ./build/benchmark "models/$engine.engine" "$1" | tee -a "$output/speed.jsonl"
  done
done

pids=()
for engine in "${engines[@]}"; do
  ./build/evaluate "models/$engine.engine" datasets/coco/val2017 "$output/$engine.json" &
  pids+=($!)
done
for pid in "${pids[@]}"; do
  wait "$pid"
done
