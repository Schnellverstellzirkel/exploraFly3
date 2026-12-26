"""Lighting sensitivity at a fixed viewpoint. Operates on numerical records only."""
import argparse
import csv
from pathlib import Path

import numpy as np
from scipy import ndimage

from audit import FILES, MARGIN, distance, occlusion, patch_list, read, tiles, transform
from metrics import linear, Y


def read_series(base):
    state = []
    for line in Path(str(base) + ".log").read_text().splitlines():
        p = line.split()
        if p and p[0] == "width":
            w, h, stride = map(int, p[1::2])
        if p and p[0] == "sample":
            state.append(list(map(float, p[2:])))
    if not state or stride != 4:
        raise ValueError(f"No 4-pixel measurement lattice at {base}")
    data = np.memmap(str(base)+".f32", np.float32, "r",
                     shape=(len(state), h//stride, w//stride, 8, 4))
    return np.array(state), data


class Geometry:
    def __init__(self, view, probe):
        source = read(next(Path(".codex-attachments").glob("**/" + FILES[view])))
        ny, nx = probe.shape[:2]
        data = np.s_[:ny*4, :nx*4]
        self.photo = linear(source[data]/255.).reshape(ny, 4, nx, 4, 3).mean((1, 3))
        self.view = view
        y, x = np.indices((ny, nx))
        self.x, self.y = 4*x+2, 4*y+2
        visible = occlusion(view, source.shape[:2])[data][2::4, 2::4]
        far = probe[..., 1, 3]
        kind = probe[..., 3, 3]
        self.masks = [visible & ndimage.minimum_filter((kind == k).astype(np.uint8),
                        size=1 + 2*((MARGIN[view]+3)//4)).astype(bool) for k in range(3)]
        self.patches = []
        for i, name, k, ix in patch_list(view):
            if isinstance(i, str):
                continue
            patch = np.zeros(source.shape[:2], dtype=bool)
            patch[ix] = True
            py, px = np.nonzero(patch[data][2::4, 2::4])
            area = np.s_[py.min():py.max()+1, px.min():px.max()+1]
            mask = self.masks[k][area]
            ref, = tiles([self.photo[area]], mask, 4)
            if len(ref):
                self.patches.append((i, k, area, mask, ref))
        # Nearby equal-cover pairs. Hold out the north face and summit on
        # Olden, and the lower half of the two portrait views. These regions
        # are chosen before testing any solar or cloud control.
        snow, cover, _, altitude = np.moveaxis(probe[..., 7, :], -1, 0)
        if view == "olden":
            holdout = (self.x < 495) & (self.y < 263)
        else:
            holdout = self.y > 690
        eligible = self.masks[1] & (snow < .08) & (far < 20000)
        groups = [eligible & ~holdout, eligible & holdout]
        self.pairs = []
        observed = np.log2(np.maximum(self.photo @ Y, 1.e-6))
        for group in groups:
            samples = []
            for axis in (0, 1):
                for offset in (4, 8):
                    target = np.arange(ny*nx).reshape(ny, nx)
                    other = np.roll(target, -offset, axis=axis)
                    def gap(values):
                        return values - values.ravel()[other]
                    use = group & group.ravel()[other] & (target < other)
                    use &= np.abs(gap(altitude)) < 100
                    use &= np.abs(gap(cover)) < .18
                    use &= np.abs(gap(np.log2(np.maximum(far, 1.)))) < .14
                    use &= np.abs(gap(observed)) > .30
                    samples.append((target[use], other[use], np.sign(gap(observed)[use])))
            self.pairs.append(tuple(np.concatenate(a) for a in zip(*samples)))

    def check(self, data, gain):
        # The test is ordinal, invariant to positive gain or a monotone
        # change of luminance. No target RGB enters any renderer state.
        hdr = data[..., 0, :3].astype(float)
        y = (hdr @ Y).ravel()
        scores = []
        for i, j, s in self.pairs:
            agreement = .5 * (1. + np.sign(y[i] - y[j]) * s)
            scores.append(np.mean(agreement) if len(s) else np.nan)

        display = transform(hdr*gain, "top80")
        for i, k, ix, mask, ref in self.patches:
            avg, = tiles([display[ix]], mask, 4)
            stats = distance(ref, avg)
            patch = data[ix][mask]
            yield dict(area=i, kind=k, n=len(ref), train=scores[0], held=scores[1],
                       direct=patch[:, 4, 3].mean(), visible=patch[:, 7, 2].mean(),
                       snow_or_f=patch[:, 7, 0].mean(), sky_b=patch[:, 5, 2].mean(),
                       **stats)


def assess(base):
    state, data = read_series(base)
    geom = Geometry(Path(base).name.split("-")[0], data[0])
    print(Path(base).name, "ordered pairs in training and held regions",
          *[len(s) for i, j, s in geom.pairs])
    for case, (az, el, cloud, phase, gain, *compression) in enumerate(state):
        for result in geom.check(data[case], gain):
            yield dict(case=case, az=az, el=el, cloud=cloud, offset=phase, gain=gain,
                       compression=compression[0] if compression else 0., **result)


def summarize(rows):
    by_case = {}
    for r in rows:
        by_case.setdefault(r['case'], []).append(r)
    count = len(by_case)
    best = max(range(1, count), key=lambda i: by_case[i][0]['train'])
    display = list(dict.fromkeys([0, 1, best]))
    print("case  azimuth elev   offset gain   training  held-out   tile ΔE00 for matched areas")
    for case in display:
        data = by_case[case]
        r = data[0]
        print(f"{case:3d} {r['az']:7.1f} {r['el']:5.1f} {r['offset']:7.0f} {r['gain']:5.1f}"
              f" {100*r['train']:8.2f}% {100*r['held']:8.2f}%  ",
              *(f"{v['area']}={v['de']:.1f}" for v in data))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("bases", nargs="+")
    args = p.parse_args()
    for path in args.bases:
        all_rows = list(assess(path))
        summarize(all_rows)
        with open(path+".csv", "w", newline="") as stream:
            out = csv.DictWriter(stream, fieldnames=all_rows[0].keys())
            out.writeheader()
            out.writerows(all_rows)
