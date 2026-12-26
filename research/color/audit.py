"""Read-only, matched-camera colour audit of native frame and input photograph."""
import argparse
import csv
import json
from pathlib import Path
import sys

import numpy as np
from PIL import Image
from scipy import ndimage

from metrics import linear, srgb, lab, oklab, delta00, Y, FILES

# Use the independently implemented camera response and inverse from the
# optics study. The forward transfer is checked against the actual frame.
sys.path.append(str(Path(__file__).resolve().parents[1] / "optics"))
from invert import invert
from chroma import transform

AREAS = json.loads(Path("research/matching/areas.json").read_text())
SUPPLEMENT = [
    ["Managed field A", "olden", 323, 682, 55, 30],
    ["Managed field B", "olden", 296, 624, 34, 15],
    ["Managed field C", "olden", 371, 625, 35, 32],
    ["Northern sky", "olden", 455, 8, 320, 86],
    ["Zenith gap", "tafjord", 598, 163, 70, 50],
    ["Cove land", "vatn", 162, 426, 275, 165],
]
SURFACE = {4: 2, 5: 2, 11: 2, 13: 2, 19: 0, "S3": 0, "S4": 0}
MARGIN = {"olden": 4, "vatn": 12, "tafjord": 6}


def read(path):
    with Image.open(path) as im:
        if im.mode not in ("RGB", "RGBA"):
            raise ValueError(f"{path} requires RGB")
        return np.asarray(im)[..., :3]


def patch_list(view):
    for i, patch in list(enumerate(AREAS)) + [(f"S{i}", p) for i, p in enumerate(SUPPLEMENT)]:
        name, region, x, y, w, h = patch
        if region == view:
            yield i, name, SURFACE.get(i, 1), np.s_[y:y+h, x:x+w]


def glider_panel(shape):
    """Approximate opaque outline of the panel in the banked view."""
    y, x = np.ogrid[:shape[0], :shape[1]]
    panel = np.interp(x, [0, 130, 270, 350, 425, 480, 555, 719],
                      [837, 761, 692, 692, 784, 851, 953, 1080])
    return y >= panel


def occlusion(view, shape):
    """Exclude the source aircraft and canopy reflections by outline only."""
    y, x = np.ogrid[:shape[0], :shape[1]]
    if view == "olden":
        return x < 955 + .25 * (786 - y)
    if view == "vatn":
        return ~(((x < 224) & (y >= 352) & (y < 482)) |
                 ((x >= 196) & (x < 246) & (y >= 540) & (y < 592)))
    return (~glider_panel(shape) & ~((x > 639) & (y > 430) & (y < 586)) &
            ~((x > 267) & (x < 330) & (y > 585) & (y < 664)))


def equivalent(photo):
    """Camera-equivalent exposure, computed once per distinct code triple."""
    key = photo.astype(np.int32) @ np.array([65536, 256, 1], np.int32)
    codes, index = np.unique(key.ravel(), return_inverse=True)
    colors = ((codes[:, None] >> np.array([16, 8, 0])) & 255) / 255.
    exposure, valid = invert(colors)
    # Reject clipped values. Do not recover any colour from clipped samples.
    valid &= np.isfinite(exposure).all(-1) & (exposure >= 0.).all(-1)
    exposure[~valid] = np.nan
    return exposure[index].reshape(photo.shape)


class Frame:
    def __init__(self, base, view=None, inverse=True):
        self.base = str(base)
        self.view = view or Path(self.base).name.split("-")[0]
        self.meta = {}
        self.compression = None
        for line in Path(self.base+".log").read_text().splitlines():
            parts = line.split()
            if parts and parts[0] in ("ambient", "direct", "sun", "cloud"):
                self.meta[parts[0]] = np.array(parts[1:], dtype=float)
            if parts and parts[0] == "gain":
                self.gain, self.steady = float(parts[1]), float(parts[3])
            if parts and parts[0] == "compression":
                self.compression = float(parts[1])
        self.photo = read(next(Path(".codex-attachments").glob("**/" + FILES[self.view])))
        self.fixed = read(self.base+".png")
        self.auto = read(self.base+"-steady.png")
        self.adaptive = read(self.base+"-adaptive.png") if self.compression else self.auto
        if self.photo.shape != self.fixed.shape or self.fixed.shape != self.auto.shape:
            raise ValueError("Camera and photograph dimensions disagree")
        shape = self.photo.shape[:2]
        self.trace = np.memmap(self.base + ".f32", np.float32, "r", shape=shape + (8, 4))
        if not np.all(np.isfinite(self.trace)):
            raise ValueError("Nonfinite radiance or geometry")
        self.hdr = self.trace[..., 0, :3]
        self.kind = self.trace[..., 3, 3].astype(int)
        self.cloud = self.trace[..., 2, 3]
        self.air = self.trace[..., 2, :3]
        self.trans = self.trace[..., 3, :3]
        self.surface = self.trace[..., 1, :3]
        self.beam = self.trace[..., 4, :3]
        self.irradiance = self.trace[..., 5, :3]
        self.distance = self.trace[..., 1, 3]
        self.normals = self.trace[..., 6, :3]
        self.visible = occlusion(self.view, shape)
        # RGBA16F storage permits truncation. One ULP at the largest
        # magnitude bounds this pixel's recorded maximum RGB residual.
        exponent = np.frexp(np.maximum(abs(self.hdr).max(-1), 2.**-14))[1]
        ulp = np.maximum(np.exp2(exponent - 11.), 2.**-24)
        self.ulp = ulp
        self.reliable = self.trace[..., 6, 3] <= (1.05 * ulp)
        self.simple = (self.reliable & (self.kind != 0) & (self.cloud == 0)
                       & (self.distance <= .72*64000.))
        margin = MARGIN[self.view]
        opaque = self.trace[..., 0, 3] < 0
        if opaque.any():
            self.visible &= ~ndimage.maximum_filter(opaque, size=2 * margin + 1)
        self.inside = [ndimage.minimum_filter((self.kind == k).astype(np.uint8),
                                               2 * margin + 1).astype(bool) for k in range(3)]
        self.target = equivalent(self.photo) if inverse else None

    def display(self, kind):
        # Include the opaque geometry drawn after the landscape. Replaying
        # the terrain fragment at an individual tree gives the wrong BRDF,
        # while its original displayed RGB and depth are still valid.
        return self.inside[kind] & self.visible

    def valid(self, kind, mask=None):
        value = self.display(kind) & self.reliable
        if mask is not None:
            value &= mask
        return value

    def check(self):
        # FP16 storage and final dither are included in these tolerances.
        subset = np.s_[::4, ::4]
        rgb = self.hdr[subset].astype(float)
        for tag, gain, image in (("fixed", self.gain, self.fixed),
                                 ("steady", self.steady, self.auto)):
            predict = 255. * srgb(transform(gain * rgb, "top80"))
            diff = np.abs(predict - image[subset])
            p99 = np.percentile(diff, 99)
            print(f"{tag:6} gain {gain:7.3f}  camera check p99 {p99:.3f} code, max {diff.max():.3f}")
            if p99 > 1.05:
                raise ValueError("Current camera transfer differs from the measured build")
        ok = self.simple & (self.kind != 0)
        err = np.abs((self.air + self.trans * self.surface - self.hdr)[ok])
        if err.size and np.any(err.max(-1) > 1.1 * self.ulp[ok]):
            raise ValueError("Air and endpoint terms do not reconstruct the matched ray")
        closure = f"{np.percentile(err,99):.7f}" if err.size else "n/a"
        print(f"Replay within FP16 tolerance {100*self.reliable.mean():.3f}%  "
              f"simple rays {ok.sum()}  closure p99 {closure}")


def tiles(sample, mask, step=16):
    """Aggregate only disjoint cells that retain half or more of their area."""
    ny, nx = np.array(mask.shape) // step
    if not ny or not nx:
        raise ValueError("Patch smaller than a tile")
    y, x = (np.array(mask.shape) - step*np.array([ny, nx])) // 2
    crop = np.s_[y:y+ny*step, x:x+nx*step]
    m = mask[crop].reshape(ny, step, nx, step)
    count = m.sum((1, 3))
    keep = count >= .5 * step * step
    def aggregate(image):
        values = (image[crop].reshape(ny, step, nx, step, 3) * m[..., None])
        return values.sum((1, 3), dtype=float)[keep] / count[keep, None]
    return [aggregate(value) for value in sample]


def distance(ref, test):
    p, q = lab(ref), lab(test)
    d, dl, ch = delta00(p, q, parts=True)
    da, db = np.median((q - p)[:, 1:], axis=0)
    ok = 100. * np.linalg.norm(oklab(ref) - oklab(test), axis=-1)
    return dict(de=np.median(d), tail=np.percentile(d, 90), dL=np.median(q[:, 0]-p[:, 0]),
                da=da, db=db, abs_l=np.median(abs(dl)), chrom=np.median(ch), ok=np.median(ok))


def diagnostics(f, ix, mask, gain):
    """Isolate path, incident light and the equivalent camera exposure."""
    trace = f.trace[ix][mask]
    t = trace.mean(axis=0, dtype=float)
    air, total = t[2, :3], t[0, :3]
    target = f.target[ix][mask]
    usable = np.isfinite(target).all(axis=1)
    simple = f.simple[ix][mask] & usable
    ratio = target[usable] @ Y / np.maximum(1.e-9, trace[usable, 0, :3] @ Y)
    res = dict(equiv_coverage=usable.mean(), simple_coverage=simple.mean(),
               beam_T=t[4, 3], ground_T=t[7, 2], cloud=t[2, 3], distance=t[1, 3],
               sky_view=t[5, 3], blue_air=air[2]/max(1.e-9, total[2]),
               visibility=t[7, 1], snow_or_fresnel=t[7, 0],
               equiv_ev=np.log2(max(1.e-9, np.median(ratio)/gain)) if ratio.size else np.nan)
    for name, vec in (("air", air), ("surface", t[1, :3]), ("hdr", total),
                      ("beam", t[4, :3]), ("sky", t[5, :3]),
                      ("equiv", np.mean(target[usable], axis=0)/gain if usable.any()
                       else np.full(3, np.nan))):
        for k, v in zip("rgb", vec):
            res[name+"_"+k] = v
    # Exact paired support for nonnegative camera-equivalent simple rays.
    # For lake water, 'beam' contains reflected sky and direct solar glint.
    # For land, it contains the diffuse and specular unscattered sunlight.
    if simple.any():
        pts = trace[simple].astype(float)
        contributions = (pts[:, 0, :3], pts[:, 2, :3],
                         pts[:, 3, :3] * pts[:, 4, :3],
                         pts[:, 3, :3] * (pts[:, 1, :3] - pts[:, 4, :3]),
                         target[simple] / gain)
        pairs = np.array([v.mean(0) for v in contributions])
    else:
        pairs = np.full((5, 3), np.nan)
    for name, vec in zip(("hdr", "air", "beam", "remaining", "equiv"), pairs):
        for k, v in zip("rgb", vec):
            res["paired_"+name+"_"+k] = v
    for k, channel in enumerate("rgb"):
        floor = trace[simple, 2, k] * gain
        value = target[simple, k]
        res["below_"+channel] = np.mean(value < floor) if value.size else np.nan
        res["below_half_"+channel] = np.mean(value < .5*floor) if value.size else np.nan
    return res


def audit(f, replay_only=False):
    print(Path(f.base).name)
    f.check()
    print("id    tiles  DE12  DEae    p90    ΔL*   Δa*   Δb*   chrom    OK   EVeq  skyB   Bair  B<air")
    for ident, name, k, ix in patch_list(f.view):
        mask = (f.valid(k) if replay_only else f.display(k))[ix]
        if mask.sum() < 64:
            print(ident, "insufficient support")
            continue
        images = [im[ix] for im in [f.photo, f.fixed, f.auto, f.adaptive]]
        step = 8 if isinstance(ident, str) else 16
        ref, fixed, auto, adaptive = tiles([linear(im / 255.) for im in images], mask, step)
        if not len(ref):
            continue
        prev, delta = distance(ref, fixed), distance(ref, auto)
        final = distance(ref, adaptive) if f.compression else delta
        replay = f.valid(k)[ix]
        extra = diagnostics(f, ix, replay, f.steady) if replay.any() else {}
        row = dict(base=Path(f.base).name, view=f.view, area=ident, name=name, kind=k,
                   n=int(mask.sum()), coverage=mask.mean(), tiles=len(ref),
                   replay_n=int(replay.sum()), replay_coverage=replay.sum()/mask.sum(),
                   gain=f.gain, steady=f.steady, fixed_de=prev['de'], compression=f.compression,
                   endpoint_de=final["de"], endpoint_dL=final["dL"], **delta, **extra)
        for tag, image in zip(("ref", "fixed", "ae"), images):
            for channel, value in zip("rgb", image[mask].mean(axis=0)):
                row[tag+"_"+channel] = value
        print(f"{str(ident):>3} {len(ref):6d} {row['fixed_de']:5.1f} {row['de']:5.1f} "
              f"{row['tail']:6.1f} {row['dL']:6.1f} {row['da']:5.1f} {row['db']:5.1f} "
              f"{row['chrom']:6.1f} {row['ok']:5.1f} {row.get('equiv_ev', np.nan):6.2f} "
              f"{row.get('sky_b', np.nan)*1000:5.1f} {row.get('blue_air', np.nan)*100:5.1f} "
              f"{row.get('below_b', np.nan)*100:6.1f}")
        yield row


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("base", nargs="+", help="One or more capture paths without extension")
    parser.add_argument("--csv", help="Optional numerical report")
    parser.add_argument("--replay-only", action="store_true",
                        help="Restrict display comparisons to successfully replayed rays")
    args = parser.parse_args()
    rows = [row for base in args.base for row in audit(Frame(base), args.replay_only)]
    if args.csv:
        with open(args.csv, "w", newline="") as stream:
            keys = dict.fromkeys(k for row in rows for k in row)
            out = csv.DictWriter(stream, fieldnames=list(keys))
            out.writeheader()
            out.writerows(rows)
