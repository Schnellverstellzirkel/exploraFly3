"""Measure dense fixed-distance vs projected-area LOD on Vulkan captures.

Reads the PNGs from branchesview dense. Colors use the laboratory shader's
square root encoding. No external images required. Produces numbers only.
"""
from pathlib import Path
import numpy as np
from PIL import Image

cache = Path(".cache/branches")


def read(name):
    with Image.open(cache / name) as frame:
        rgb = np.asarray(frame)[..., :3]
        assert rgb.shape == (1080, 1920, 3)
        mask = np.any(rgb != rgb[0, 0], axis=2)
        assert .05 < mask.mean() < .95
        linear = np.square(rgb.astype(np.float32) / 255)
        return linear @ np.array([.2126, .7152, .0722], dtype=np.float32), mask


baseline, old = read("dense.png")
adaptive, new = read("dense-adaptive.png")
print("silhouette coverage", old.mean(), new.mean())
print("silhouette IoU", (old & new).sum() / (old | new).sum())
print("covered mean Y", baseline[old].mean(), adaptive[new].mean())
for size in [1, 4, 12, 24]:
    # The 1080-line frame is an exact multiple of every block size.
    def means(image):
        return image.reshape(1080 // size, size, 1920 // size, size).mean(axis=(1, 3))

    error = np.abs(means(baseline) - means(adaptive))
    print("block width", size, "mean absolute Y error", error.mean(),
          "p95", np.percentile(error, 95))
