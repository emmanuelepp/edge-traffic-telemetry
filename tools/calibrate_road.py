import argparse
from pathlib import Path

import cv2
import numpy as np
import yaml
from scipy.optimize import least_squares

LANE_WIDTH = 3.5
LANE_WIDTH_ERROR = 0.25
CENTER_ERROR = 0.015
DISTORTION_ERROR = 0.3
CAR = (4.8, 1.85, 1.6)


def read_marks(path):
    marks = yaml.safe_load(path.read_text())
    along, line_numbers, pixels = [], [], []
    for line_number, line in enumerate(marks["lines"]):
        for dash_number, ends in enumerate(line):
            start = dash_number * (marks["dash"] + marks["gap"])
            for position, pixel in zip((start, start + marks["dash"]), ends):
                if pixel is not None:
                    along.append(position)
                    line_numbers.append(line_number)
                    pixels.append(pixel)
    return marks["image"], np.array(along), np.array(line_numbers), np.array(pixels, float)


def unpack(values):
    return {
        "focal": values[0],
        "center_y": values[1],
        "distortion": values[2:4],
        "rotation": values[4:7],
        "translation": values[7:10] * 10,
        "lane_width": values[10],
        "shifts": np.concatenate([[0.0], values[11:]]),
    }


def project(points, camera, image):
    width, height = image
    focal = camera["focal"] * width
    matrix = np.array([[focal, 0, width / 2], [0, focal, camera["center_y"] * height], [0, 0, 1]])
    lens = np.array([*camera["distortion"], 0, 0])
    pixels, _ = cv2.projectPoints(points, camera["rotation"], camera["translation"], matrix, lens)
    return pixels.reshape(-1, 2)


def road_points(along, line_numbers, camera):
    across = line_numbers * camera["lane_width"]
    return np.stack([along + camera["shifts"][line_numbers], across, np.zeros(len(along))], 1)


def fit_camera(image, along, line_numbers, pixels):
    def errors(values):
        camera = unpack(values)
        found = project(road_points(along, line_numbers, camera), camera, image)
        return np.concatenate(
            [
                (found - pixels).ravel(),
                [
                    (camera["lane_width"] - LANE_WIDTH) / LANE_WIDTH_ERROR,
                    (camera["center_y"] - 0.5) / CENTER_ERROR,
                    camera["distortion"][1] / DISTORTION_ERROR,
                ],
            ]
        )

    best = None
    for focal in (0.5, 0.75):
        for distortion in (-0.1, -0.3):
            tilt = 1.2
            start = [focal, 0.5, distortion, 0, tilt, 0, 0, -along.mean() / 10, 0.1, 1.8]
            start += [LANE_WIDTH] + [0.0] * line_numbers.max()
            result = least_squares(errors, start, x_scale="jac", max_nfev=500)
            if best is None or result.cost < best.cost:
                best = result
    camera = unpack(best.x)
    found = project(road_points(along, line_numbers, camera), camera, image)
    return camera, np.sqrt(((found - pixels) ** 2).sum(1).mean())


def undistort(pixels, camera, image):
    width, height = image
    center = np.array([width / 2, camera["center_y"] * height])
    distorted = (pixels - center) / (camera["focal"] * width)
    points = distorted.copy()
    for _ in range(40):
        radius = (points**2).sum(1, keepdims=True)
        first, second = camera["distortion"]
        points = distorted / (1 + first * radius + second * radius**2)
    return points


def fit_homography(camera, image, along, lines):
    length, width, height = CAR
    xs = np.linspace(along.min() + length, along.max() - length, 24)
    ys = np.linspace(-camera["lane_width"], lines * camera["lane_width"], 14)
    places = np.array([(x, y) for x in xs for y in ys])
    rotation, _ = cv2.Rodrigues(camera["rotation"])
    up = np.sign((-rotation.T @ camera["translation"])[2])

    corners = []
    for x in (-length / 2, 0, length / 2):
        for y in (-width / 2, width / 2):
            for z in (0, height * 0.6, height):
                x_there = x if z < height else x * 0.55
                offset = np.array([x_there, y, z * up])
                points = np.column_stack([places, np.zeros(len(places))]) + offset
                corners.append(project(points, camera, image))
    corners = np.array(corners)
    middle = (corners[:, :, 0].min(0) + corners[:, :, 0].max(0)) / 2
    bottom = corners[:, :, 1].max(0)
    homography, _ = cv2.findHomography(
        undistort(np.stack([middle, bottom], 1), camera, image), places
    )
    return homography


def main():
    parser = argparse.ArgumentParser(description="Measure the road with its lane dashes")
    parser.add_argument("--marks", type=Path, default=Path("configs/road.local.yaml"))
    args = parser.parse_args()

    image, along, line_numbers, pixels = read_marks(args.marks)
    camera, error = fit_camera(image, along, line_numbers, pixels)
    homography = fit_homography(camera, image, along, line_numbers.max() + 1)
    rotation, _ = cv2.Rodrigues(camera["rotation"])
    position = -rotation.T @ camera["translation"]

    print(f"# {len(pixels)} marks, average error {error:.1f} px")
    print(f"# lanes {camera['lane_width']:.2f} m wide, camera {abs(position[2]):.1f} m high")
    print("road:")
    print(f"  focal: {camera['focal']:.5f}")
    print(f"  center: [0.5, {camera['center_y']:.5f}]")
    print(f"  distortion: [{', '.join(f'{value:.5f}' for value in camera['distortion'])}]")
    print(f"  homography: [{', '.join(f'{value:.6f}' for value in homography.ravel())}]")


if __name__ == "__main__":
    main()
