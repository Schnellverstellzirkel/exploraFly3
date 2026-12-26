"""Numerical comparison of original photographs with native, paired renders.

Read-only. Statistics in encoded display RGB units [0,255]. The masks select
sky, land, or water using the engine depth pass, eroded by 4 pixels to limit
misclassification near silhouettes. They do not correct photo alignment.
"""
import json
from pathlib import Path
import sys

import numpy as np
from PIL import Image
from scipy import ndimage

def rgb(path):
    with Image.open(path) as image:
        return np.asarray(image)[:, :, :3]

def evaluate(root, region, spectral=False):
    names = {"olden": "1000154371.jpg", "vatn": "1000154367.jpg"}
    photo = next(Path(".codex-attachments").glob("**/" + names[region]))
    views = {"photo": rgb(photo)}
    if spectral:
        views["three"] = rgb(root / ("base-" + region + ".png"))
        views["spectral"] = rgb(root / (region + ".png"))
    else:
        for name in ("both", "ambient", "eye", "physical"):
            views[name] = rgb(root / (region + "-" + name + ".png"))
    labels = rgb(root / (region + "-mask.png"))
    for name, view in views.items():
        if view.shape != labels.shape:
            raise ValueError(f"{name} size {view.shape}, labels {labels.shape}")
    classes = labels.argmax(axis=2)
    masks = [ndimage.binary_erosion(classes == j, iterations=4) for j in range(3)]
    y = np.array([.2126, .7152, .0722])
    def sample(name, mask):
        if mask.sum() < 64:
            return
        print(f"{region} {name}  n={mask.sum()}   mean RGB · Y' · MAE RGB")
        for key, image in views.items():
            color = image[mask].mean(axis=0)
            mae = np.abs(image[mask].astype(float) - views["photo"][mask]).mean()
            print(f"{key:9s} {color[0]:6.2f} {color[1]:6.2f} {color[2]:6.2f}"
                  f"  {color @ y:6.2f}  {mae:6.2f}")
    for name, mask in zip(("sky","land","water"), masks):
        sample(name, mask)
    regions = json.loads(Path("research/matching/areas.json").read_text())
    for i, index in ((1,1),(3,1),(4,2),(5,2),(11,2),(13,2),(14,1)):
        name, place, x, top, w, h = regions[i]
        if place != region:
            continue
        selected = np.zeros_like(masks[index])
        selected[top:top+h,x:x+w] = True
        sample(name, selected & masks[index])

if __name__ == "__main__":
    for region in ("olden","vatn"):
        evaluate(Path(sys.argv[1]), region, "--spectrum" in sys.argv[2:])
