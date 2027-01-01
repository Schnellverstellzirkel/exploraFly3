"""Compare registered mineral/leaf coverage against nearby, withheld observations.

The reference is another 10 m optical observation. This is a forward-model
test of repeatability, not an independent metre-scale classification.
"""

import argparse

import exposure as obs
import numpy as np
import quarries
from fetch import download_optical, work
from scipy import ndimage as ndi

from build import fields


def stats(a):
    return " ".join(
        f"{n:.4f}"
        for n in (np.mean(a), np.mean(abs(a)), np.sqrt(np.mean(a * a)), np.percentile(abs(a), 90))
    )


def score(window, faces):
    name, _, _, w, h, _ = window
    mask = quarries.survey_mask(window, faces)
    inside = quarries.domain(mask) >= 0.5
    dtm = quarries.terrain(work, window)
    rgb, cover, (dx, dy) = obs.invert(work, window, inside, dtm)
    # A bilinear reconstruction receives exactly the same calibration
    # and samples. Only subpixel placement and sensor inversion differ.
    y, x = np.indices((h, w))
    pos = ((y + 0.5 - dy) * 0.1 - 0.5, (x + 0.5 - dx) * 0.1 - 0.5)
    interp = ndi.map_coordinates(obs.foliage(rgb), pos, order=1, mode="nearest")
    structure, _ = obs.intercept(dtm, obs.height(work, window))
    assert np.all((cover >= 0.0) & (cover <= 1.0))
    alpha = mask * (1.0 - cover)
    quantized = obs.reduce_cell(alpha)
    assert np.isclose(alpha.sum(), 6.25 * quantized.sum(), atol=1.0e-6, rtol=0.0)
    # Isolate the information lost in the atlas, before the N50 clip.
    coarse = np.rint(obs.reduce_cell(cover) * 255.0) / 255.0

    def lift(row):
        # The middle metre of each group straddles the texel boundary.
        a = row.reshape(*row.shape[:-1], -1, 2)
        x, y = a[..., 0], a[..., 1]
        return np.stack((x, x, 0.5 * (x + y), y, y), axis=-1).reshape(*row.shape[:-1], -1)

    atlas = lift(lift(coarse).T).T
    for scene in obs.scenes[1:]:
        data = obs.optical(work, window, scene) * 0.0001
        test = obs.foliage(data)
        sx, sy = obs.register(structure, data, inside)
        a, b = obs.psf(w, sx), obs.psf(h, sy)
        target = test[inside]
        residuals = np.stack(
            [(obs.predict(a, img, b)[inside] - target) for img in (interp, cover, atlas)]
        )
        print(scene[10:18], name, len(target), f"offset {sx:+d},{sy:+d}", stats(residuals[2]))
        yield scene, residuals


def main(fetch):
    if fetch:
        download_optical(obs.scenes[1:])
    faces = quarries.local_faces(fields(work / "Stryn.zip", b"Steinbrudd"))
    errors = {scene: [] for scene in obs.scenes[1:]}
    print("Date | location | N | offset m | bias, MAE, RMSE, P90 in packed estimate")
    for window in quarries.windows:
        for scene, delta in score(window, faces):
            errors[scene].append(delta)
    for scene, samples in errors.items():
        a = np.concatenate(samples, axis=1)
        for key, row in zip(("linear", "guided", "packed"), a, strict=True):
            print(scene[10:18], key, row.size, stats(row))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--fetch", action="store_true", help="also fetch the two withheld acquisitions"
    )
    main(parser.parse_args().fetch)
