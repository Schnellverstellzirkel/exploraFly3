"""Rebuild or audit coastal land cover. See coastfit.md and assets/SOURCES.md."""

import subprocess
from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path

import numpy as np

# Hash uncompressed survey words, so zstd build and level are immaterial.
# The other two inputs come from research/geology/rebuild.
SOURCES = {
    "fjord": (
        2.5,
        "754537ff19860301c4c05ab423ad6ab7397f0413208d56976065659e167d120c",
        "9cead6cb3d9bd5a78e2dc1288220b87dfd3516158b4810493d6be27fc7e263db",
        "e1d3bc6290709c2d679f2dae017876c01f23ffeb4e029b35b42192432cde3cb9",
    ),
    "olden": (
        34.05,
        "ee6a826bed07f3578e8201060d4e3a99ad803801d7cffbe25181deb4042eaf1d",
        "1e7d7d5a1588f556b6b061dbe5e6b184f0288509bd2d16a71135fcbe16c3015c",
        "ebc80dd8097f19a8bbd89dc6f0855e83f26171ec11b9132520ed0d75a168395c",
    ),
}
N = 4096


def decode(data):
    return subprocess.check_output(["zstd", "-qdc"], input=data)


def terrain(raw):
    if raw[:4] != b"EFH1":
        raise ValueError("Unexpected terrain format")
    lo, hi = np.frombuffer(decode(raw[4:]), "u1").reshape(2, N, N)
    z = lo.astype("<u2") | (hi.astype("<u2") << 8)
    d = (z >> 1) ^ -(z & 1)
    h = d.cumsum(axis=0, dtype="<u2").cumsum(axis=1, dtype="<u2")
    return h.astype("f") / 16 - 128


def corners(h):
    return h[:-1, :-1], h[:-1, 1:], h[1:, :-1], h[1:, 1:]


def describe(tag, mask, words):
    # L1 distance between scalar CDFs integrates to Wasserstein-1 in one
    # dimension. The semideviation checks spatial coherence separately.
    samples = words[mask]
    histograms = []
    means = []
    for shift in (4, 8, 12, 0):
        v = (samples >> shift) & 15
        histograms.append(np.cumsum(np.bincount(v, minlength=16)) / len(v))
        means.append(v.mean() / 15)
    crown = words >> 12
    spatial = []
    for d in (1, 3, 10, 30):
        valid = mask[:, :-d] & mask[:, d:]
        a = crown[:, :-d][valid].astype("f")
        b = crown[:, d:][valid].astype("f")
        spatial.append(np.sqrt(0.5 * np.mean((a - b) ** 2)) / 15)
    print(tag, len(samples), np.round(means, 4), np.round(spatial, 4))
    return np.array(histograms)


def audit(datum, survey, surface, old, updated):
    before = np.frombuffer(old, "<u2").reshape(N, N)
    after = np.frombuffer(updated, "<u2").reshape(N, N)
    if np.any(before[-1] != after[-1]) or np.any(before[:, -1] != after[:, -1]):
        raise AssertionError("Modified border")
    before, after = before[:-1, :-1], after[:-1, :-1]
    a, b, c, d = corners(terrain(surface))
    height = (a + b + c + d) * 0.25
    slope = np.degrees(np.arctan(np.hypot(b + d - a - c, c + d - a - b) * 0.05))
    wet = (a < 0) & (b < 0) & (c < 0) & (d < 0)
    original = np.frombuffer(survey, "<f4").reshape(N, N) - datum
    drop = sum(corners(original)) * 0.25 - height
    distance = (np.abs(10.0 * np.arange(N - 1) - 20475.0) + 5.0) ** 4
    outside = distance[:, None] + distance[None, :] > 10680.0**4
    changed = before != after
    if np.any(changed & (wet | ~outside | (drop <= 20))):
        raise AssertionError("Changed protected cell")
    print("changed", changed.sum(), "previously empty", (changed & (before == 0)).sum())

    old_snow, new_snow = (before >> 8) & 15, (after >> 8) & 15
    if np.any(new_snow > old_snow):
        raise AssertionError("Snow grew after lowering")
    low = (height > 0) & (height < 200)
    for name, cover in [("before", old_snow), ("after", new_snow)]:
        heavy = low & (cover >= 9)
        print(
            name,
            "snow ≥9/15 below 200 m",
            heavy.sum(),
            "lowered >20 m",
            (heavy & (drop > 20)).sum(),
        )
    if np.any(low & (drop > 100) & (new_snow >= 9)):
        raise AssertionError("Lowland snow retained after large transfer")

    i = np.arange(N - 1) // 80
    held = ((3 * i[:, None] + i[None, :]) % 7 == 0) & (np.abs(drop) < 0.1)
    for bottom, top in ((100, 400), (950, 1300)):
        print(bottom, top, "n [NDVI snow canopy brightness] [canopy 10 30 100 300 m]")
        band = (height > bottom) & (height < top) & (slope >= 15) & (slope <= 35)
        target = describe("reference", held & band, before)
        gap = []
        for name, words in [("before", before), ("after", after)]:
            hist = describe(name, band & (drop > 150), words)
            gap.append(np.sum(np.abs(hist - target)) / (15 * 4))
        print("mean marginal distance", np.round(gap, 4))
        if gap[1] > 0.35 * gap[0]:
            raise AssertionError("Poor agreement with environmental analogues")


def run(args, region):
    print(region, flush=True)
    level, vh, sh, eh = SOURCES[region]
    source = args.source / f"{region}.veg"
    out = args.destination / source.name
    dtm = args.survey / f"{region}-h.f32"
    efh = Path("assets") / f"{region}.efh"
    old = decode(source.read_bytes())
    survey, surface = dtm.read_bytes(), efh.read_bytes()
    for path, data, digest in [
        (source, old, vh),
        (dtm, survey, sh),
        (efh, surface, eh),
    ]:
        if sha256(data).hexdigest() != digest:
            raise ValueError(f"{path} differs from the original pre-transfer input")
    if args.model:
        if out.resolve() == source.resolve():
            raise ValueError("Use a separate output directory")
        args.destination.mkdir(parents=True, exist_ok=True)
        subprocess.run([args.model, region, efh, dtm, out], input=old, check=True)
    data = decode(out.read_bytes())
    print("decoded", sha256(data).hexdigest())
    audit(level, survey, surface, old, data)


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument(
        "source", type=Path, help="directory with the two original .veg files"
    )
    parser.add_argument(
        "destination", type=Path, help="directory with revised .veg files"
    )
    parser.add_argument("--survey", type=Path, default=Path(".cache/geology"))
    parser.add_argument(
        "--model", type=Path, help="run coastfit before checking outputs"
    )
    options = parser.parse_args()
    for island in SOURCES:
        run(options, island)
