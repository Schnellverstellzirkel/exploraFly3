"""Measure registered patch statistics. Only the renderer writes images."""

from pathlib import Path
import json
import sys

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter


def patch(path, area):
    with Image.open(path) as image:
        x, y, w, h = area
        return np.asarray(image)[y : y + h, x : x + w, :3].astype(float)


def direction(band):
    # Image coordinates. The eigenvector of least change follows a ridge.
    dy, dx = np.gradient(band)
    grad = np.stack((dx.flatten(), dy.flatten()))
    values, vectors = np.linalg.eigh(grad @ grad.T)
    contrast = (values[1] - values[0]) / max(1e-10, values.sum())
    degrees = np.rad2deg(np.arctan2(vectors[1, 0], vectors[0, 0])) % 180
    return contrast, degrees


def measure(image):
    mean = image.mean((0, 1))
    y = image @ np.array([0.2126, 0.7152, 0.0722])
    last = y
    features = []
    for radius in (1, 2, 4, 8, 16, 32):
        low = gaussian_filter(y, radius)
        band = last - low
        features.append((np.sqrt(np.mean(band * band)), *direction(band)))
        last = low
    return mean, y.std(), features


def main(index, inputs):
    spec = json.loads(Path("research/matching/areas.json").read_text())
    name, place, *area = spec[index]
    ref = {"olden": "1000154371.jpg", "vatn": "1000154367.jpg"}[place]
    photo = next(Path(".codex-attachments").glob("**/" + ref), Path("work") / ref)
    print(name, area)
    print("Name • RGB • Y sd • Y residual RMS, coherence and ridge angle at 1/2/4/8/16/32px")
    for path in [photo, "work/frames/" + place + "-initial.png", *inputs]:
        rgb, sigma, features = measure(patch(path, area))
        print(
            f"{Path(path).name:22s}",
            " ".join(f"{c:5.1f}" for c in rgb),
            f"{sigma:5.2f}",
            " ".join(f"{r:5.2f} {c:.2f}@{d:3.0f}" for r, c, d in features),
        )


if __name__ == "__main__":
    main(int(sys.argv[1]), sys.argv[2:])
