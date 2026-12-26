"""Read-only measurements on local engine frames and supplied photos."""
from pathlib import Path
import json
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "matching"))
from measure import evaluate
from texture import statistics


def compare(region, reference):
    root = Path(".cache/erosion/ab")
    modes = ("base", "model")
    masks = [root / f"{region}-{m}-mask.png" for m in modes]
    for path in masks:
        evaluate(path)
    a, b = [np.asarray(Image.open(path)) for path in masks]
    print(region, "changed surface classes", np.any(a != b, axis=2).sum())
    rgb = [np.asarray(Image.open(root / f"{region}-{m}.png"))[:, :, :3] for m in modes]
    d = np.max(abs(rgb[0].astype(int) - rgb[1].astype(int)), axis=2)
    print("changed pixels", np.count_nonzero(d), "mean maximum channel delta", d.mean())
    photo = np.asarray(Image.open(next(Path(".codex-attachments").glob("**/" + reference))))
    assert photo.shape[:2] == d.shape
    print("index, site, changed pixels, then luma stdev and 1/2/4/8 px bands for photo, base, model")
    areas = json.loads(Path("research/matching/areas.json").read_text())
    for i, (name, site, x, y, w, h) in enumerate(areas):
        if site == region:
            area = np.s_[y:y+h, x:x+w]
            print(i, name, np.count_nonzero(d[area]))
            for image in (photo, *rgb):
                _, s, q = statistics(image[area])
                print(f"{s:6.2f}", q[:4].round(2))


if __name__ == "__main__":
    compare("vatn", "1000154367.jpg")
    compare("olden", "1000154371.jpg")
