"""Numerical displacement analysis only. Reads the CSVs produced by measure.sh."""
from pathlib import Path
import sys
import numpy as np
from scipy import signal

CACHE = Path(".cache/rhythm")
HZ = 60_000 / 1001
BLOCK = 30
PAD = 15
SNIPS = dict(takeoff=(743229, 1323), bank=(743229, 1210), approach=(743229, 1005),
             entry=(720624, 112), turn=(720624, 162), steep=(720624, 157))


def load(name):
    return np.loadtxt(CACHE / name, delimiter=",", skiprows=1)


def cadence():
    for source, ranges in [(743229, [(120, 1443), (1443, 2653), (2653, 3990), (3990, 4995)]),
                           (720624, [(0, 10800)])]:
        d = load(f"{source}.cuts")
        print(source, "frames", len(d), "potential cuts", np.flatnonzero(d[1:, 2] > 16)+1)
        for start, stop in ranges:
            sad = d[start+1:stop, 2]
            print("  adjacent luma difference, minimum and even/odd medians",
                  start, stop, round(sad.min(), 3),
                  round(np.median(sad[::2]), 3), round(np.median(sad[1::2]), 3))


def check_pts(a, file):
    # The grid mean in every pass must match the corresponding full-scan frame.
    full = load(f"{file}.cuts")
    assert np.array_equal(a[:, -1], full[a[:, 0].astype(int), 1]), "frame alignment mismatch"


def hp(a, cutoff=5, frequency=HZ):
    sos = signal.butter(3, cutoff, btype="high", fs=frequency, output="sos")
    return signal.sosfiltfilt(sos, a, axis=0)


def runs(mask):
    return np.flatnonzero(np.diff(np.r_[False, mask, False])).reshape(-1, 2)


def rms(x):
    return np.sqrt(np.mean(np.square(x), axis=0))


def tracks(tag, linear=False):
    p = load(f"{tag}.csv")
    d = p.reshape(-1, int(1 + p[:, 1].max()), p.shape[1])
    source, frames = SNIPS[tag]
    assert len(d) == frames
    check_pts(d[:, 0], source)
    column = 8 if linear else 5
    valid = d[:, :, column+2] >= .8
    return d[:, 0, 0].astype(int), d[:, :, column:column+2], valid


def split(x, valid, cutoff=5):
    # Filter only contiguous reliable runs. Exclude both ends of each run.
    filtered = np.full_like(x, np.nan)
    for k in range(x.shape[1]):
        for a, b in runs(valid[:, k]):
            if b - a >= 2 * PAD + BLOCK:
                filtered[a+PAD:b-PAD, k] = hp(x[a:b, k], cutoff)[PAD:-PAD]
    return filtered


def windows(f, filtered, needed):
    # Rows are samples. For any one block every active anchor must be valid
    # throughout the block, including the filter padding applied by split().
    out = []
    for i, block in enumerate(np.lib.stride_tricks.sliding_window_view(filtered, BLOCK, axis=0)):
        v = block[np.isfinite(block).all(axis=(1, 2))]
        n = len(v)
        if n < needed:
            continue
        centroid = v.mean(axis=0)
        # Common is the mean cross-anchor inner product in pixel². Differences
        # include true location-dependent motion as well as measurement noise.
        energy = np.mean(np.sum(v**2, axis=1))
        common = (n*np.mean(np.sum(centroid**2, axis=0)) - energy)/(n-1)
        error = energy - common
        out.append(((f[i]+(BLOCK-1)*.5)/HZ, np.sqrt(max(common, 0)),
                    np.sqrt(max(error, 0)), np.sqrt(energy), i))
    return np.asarray(out)


def summarize(name, w):
    peak = w[w[:, 1].argmax()]
    print(f"{name:15} {len(w):5} eligible blocks", end=" ")
    print("common p10/50/95/max", np.round(np.percentile(w[:, 1], [10, 50, 95, 100]), 4),
          "peak s %.3f" % peak[0], "disagreement p50/at peak",
          np.round([np.median(w[:, 2]), peak[2]], 4),
          "raw RMS p50/at peak", np.round([np.median(w[:, 3]), peak[3]], 4))


def transient(filtered, w):
    peak = w[:, 1].argmax()
    i = int(w[peak, -1])
    j = np.flatnonzero(w[:, 1] > .5*w[peak, 1])
    # Duration of the contiguous half-height lobe of the RMS envelope.
    interval = next(chunk for chunk in np.split(j, np.flatnonzero(np.diff(w[j, -1]) > 1)+1)
                    if peak in chunk)
    v = filtered[i:i+BLOCK]
    y = v[:, np.isfinite(v).all(axis=(0, 2))].mean(axis=1)
    freq, power = signal.periodogram(y, fs=HZ, window="hann", axis=0)
    bins = power.sum(axis=1).argsort()[-3:][::-1]
    print("  peak RMS half-height span", np.round(w[interval[[0, -1]], 0], 3),
          "RMS xy", np.round(rms(y), 4), "largest Hann bins Hz", np.round(freq[bins], 3))
    return i


def leave_one_out(f, filtered):
    # Use one common time support for all subsets so only the anchor choice
    # changes. This is a sensitivity test, not a resampling-based interval.
    full = filtered.copy()
    full[~np.isfinite(full).all(axis=(1, 2))] = np.nan
    n = full.shape[1]
    estimates = []
    for k in range(n):
        trial = windows(f, np.delete(full, k, axis=1), n-1)
        peak = trial[:, 1].argmax()
        estimates.append((np.median(trial[:, 1]), trial[peak, 1], trial[peak, 0]))
    print("  one anchor omitted", len(trial), "windows, median / peak / time ranges",
          np.round(np.percentile(estimates, [0, 100], axis=0), 4))


def skyline(tag, f, x, ok, peak):
    number = 180 if tag == "takeoff" else 4680
    a = load(f"horizon-{number}.csv")
    assert len(a) == 300
    check_pts(a, "743229")
    sample = a[:, 0].astype(int) - f[0]
    assert ok[sample].all()
    cabin = np.median(hp(x[sample, :, 1]), axis=1)
    sky = hp(a[:, [1, 4, 7]])
    j = np.arange(BLOCK) + f[peak] - number
    print(tag, "peak vertical RMS cabin", round(rms(cabin[j]), 4),
          "sky", np.round(rms(sky[j]), 4), "sky minus cabin",
          np.round(rms(sky[j]-cabin[j, None]), 4),
          "support minima", a[j][:, [2, 5, 8]].min(axis=0))
    ratios = []
    for i in range(PAD, len(a)-PAD-BLOCK+1):
        block = slice(i, i+BLOCK)
        if a[block, 5].min() >= .8:
            y = sky[block, 1]
            ratios.append(rms(y)/rms(y-cabin[block]))
    print("  landscape / relative RMS, central strip", len(ratios), "blocks, quartiles",
          np.round(np.percentile(ratios, [25, 50, 75]), 3))


def arch():
    a = np.concatenate([load(f"arch-{i}.csv") for i in range(0, 10800, 1080)])
    assert np.array_equal(a[:, 0], np.arange(10800)), "arch pass contains gaps"
    check_pts(a, "720624")
    f = a[:, 0].astype(int)
    edge = a[:, [1, 7]]
    slope = a[:, [2, 8]]
    # Separate silhouette fits. Bolt occlusion reduces right support.
    def select(nl, el, nr, er, ds, width):
        good = (a[:, 5] >= nl) & (a[:, 6] < el) & (a[:, 11] >= nr) & (a[:, 12] < er)
        good &= np.abs(slope[:, 0]-slope[:, 1]) < ds
        good &= np.abs(edge[:, 1]-edge[:, 0]-70) < width
        return good

    for thresholds in [(270, .6, 220, .9, .055, 9), (320, .4, 250, .7, .035, 6)]:
        mask = select(*thresholds)
        trial = split(edge[:, :, None], np.repeat(mask[:, None], 2, axis=1))
        summarize(f"arch/{thresholds[0]} rows", windows(f, trial, 2))
    valid = select(300, .5, 240, .8, .045, 7)
    print("arch reliable", valid.sum(), "of", len(f),
          "left x and local tangent atan(dx/dy) degrees p1,50,99",
          np.round(np.percentile(edge[valid, 0], [1, 50, 99]), 3),
          np.round(np.percentile(np.degrees(np.arctan(slope[valid, 0])), [1, 50, 99]), 3))
    ok = np.repeat(valid[:, None], 2, axis=1)
    for cutoff in (15, 8, 5):
        filtered = split(edge[:, :, None], ok, cutoff)
        summarize(f"arch/{cutoff}", windows(f, filtered, 2))
    shared = np.isfinite(filtered[:, :, 0]).all(axis=1)
    print("matched high-pass frames", shared.sum(), "correlation",
          round(np.corrcoef(filtered[shared, :, 0].T)[0, 1], 3))
    return slope[:, 1], filtered[:, 1, 0]


def check_bolts(tag, f, x, filtered, slope, edge):
    # At a fixed screen row the apparent x shift of a sloped curve is
    # dx - (dx/dy) * dy. Interpolate between the two bracketing bolts.
    y0 = load(f"{tag}.csv")[:x.shape[1], 3]
    prediction = np.array([np.interp(240, y, d[:, 0]-slope[t]*d[:, 1])
                           for y, d, t in zip(y0+x[:, :, 1], filtered, f)])
    valid = np.isfinite(prediction+edge[f])
    a, b = prediction[valid], edge[f[valid]]
    print(tag, len(a), "bolt/edge correlation", round(np.corrcoef(a, b)[0, 1], 4),
          "RMS difference", round(rms(a-b), 4))


def analyze_tracks():
    slope, edge = arch()
    for tag in SNIPS:
        f, x, ok = tracks(tag)
        print(tag, f[0], f[-1], "reliable frames", ok.sum(axis=0))
        for cutoff in (15, 8, 5):
            filtered = split(x, ok, cutoff)
            w = windows(f, filtered, 3)
            summarize(f"{tag}/{cutoff}Hz", w)
        d = np.median(x, axis=1)
        print("P01 to P99 unfiltered range xy", np.round(np.ptp(np.percentile(
            d[ok.all(axis=1)], [1, 99], axis=0), axis=0), 2))
        if tag == "takeoff":
            summarize("lifted", w[(w[:, 0] > 16.7) & (w[:, 0] < 23.8)])
        if tag == "bank":
            summarize("steady", w[(w[:, 0] > 39.0) & (w[:, 0] < 43.8)])
        if tag == "approach":
            summarize("early", w[w[:, 0] < 75])
        if SNIPS[tag][0] == 743229:
            peak = transient(filtered, w)
            leave_one_out(f, filtered)
            if tag != "bank":
                skyline(tag, f, x, ok, peak)
        else:
            check_bolts(tag, f, x, filtered, slope, edge)
        g, y, good = tracks(tag, linear=True)
        assert np.array_equal(f, g)
        other = split(y, good)
        summarize(f"{tag}/linear", windows(g, other, 3))
        valid = np.isfinite(filtered+other).all(axis=(1, 2))
        change = np.median((filtered-other)[valid], axis=1)
        print("  interpolation RMS change", round(np.linalg.norm(rms(change)), 4))


def route_comparison():
    table = load("routes.csv")
    print("route, mount, angle p95/max (deg), hardware RMS med/p95/max (px), "
          "central direction RMS rigid/stabilized and ratio (px)")
    all_hardware, all_ratios = [], []
    for route in sorted(set(table[:, 0].astype(int))):
        for mount in range(4):
            a = table[(table[:, 0] == route) & (table[:, 1] == mount)]
            assert np.array_equal(a[:, 2], np.arange(0, 60*240, 4))
            filtered = hp(a[:, 4:], frequency=60)[PAD:-PAD]
            hardware = np.sum(filtered[:, :2]**2, axis=1)
            blocks = np.sqrt(np.convolve(hardware, np.ones(BLOCK)/BLOCK, mode="valid"))
            rigid = np.linalg.norm(rms(filtered[:, 2:5]))
            stabilized = np.linalg.norm(rms(filtered[:, 5:8]))
            all_hardware.append(blocks)
            all_ratios.append(stabilized/rigid)
            print(route, mount, np.round(np.percentile(a[:, 3], [95, 100]), 5),
                  np.round(np.percentile(blocks, [50, 95, 100]), 5),
                  np.round([rigid, stabilized, stabilized/rigid], 5))
    print("all hardware p50/95/max", np.round(np.percentile(all_hardware, [50, 95, 100]), 5))
    print("direction ratio min/med/max", np.round(np.percentile(all_ratios, [0, 50, 100]), 5))


if __name__ == "__main__":
    if "--routes" in sys.argv:
        route_comparison()
    else:
        cadence()
        analyze_tracks()
