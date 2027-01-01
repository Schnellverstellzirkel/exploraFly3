# Making small displacements accumulate without centroid drift

The old history readback moved a constant ramp relative to its predicted
position even with exact reprojection. This matters when resolving
a face kilometres away. Its position on the sensor can advance a small
fraction of a pixel per frame for dozens of frames.

[Yang, Liu and Salvi](https://research.nvidia.com/labs/rtr/publication/yang2020survey/)
separate image reconstruction, accumulation and history validation.
[Temporal super resolution via multisampling](https://filmicworlds.com/blog/temporal-super-resolution-via-multisampling/)
explores extra sample storage. The constraint here is to keep the current
HDR history and five bilinear reads. We changed how those taps estimate
an off-grid point, then retested the history lifetime.

## Construction

Measure phase `t` from the left texel centre along one axis. Combining
the two central weights with one bilinear read gives four weights at
positions −1, 0, 1, 2.

    s = t (1 − t)
    w = [−L, (1+a) (1−u), (1+a) u, −R]
    a = L + R

With the earlier fixed cubic parameter k = .75, the first moment misses
the query by `(2k−1) s (1−2t)`, up to .0481 pixels per sample.
A single k = .5 fixes this but also weakens mid-phase contrast.
Set the first moment to t and the third central moment to zero. This
eliminates the linear and cubic terms in the Taylor expansion of the
interpolation error. Solving gives

    (1+a) u = t + 3R − a
    R = t a + s (1−2t) / 6
    L = a − R

The remaining second central moment is `s−2a`. We choose
`a = s (.5+s)` so this becomes `−2s²`. It vanishes quadratically
near integer alignment and reaches the former −.125 at a half pixel.
This is a mild sharpening term. As before, the cross adds both axis
corrections and drops their product. The moment identities hold
for a signal varying purely along either axis, in the interior, before
finite sampler precision, clamping or colour transformations. Diagonal
detail and silhouette changes remain harder cases.

For motion `v` in maximum-axis sensor pixels per frame, the new lower
bound on current weight is `(1+smoothstep(.15,.80,v)) (.125+.375 max(s))`.
This empirical schedule preserves a long history at very slow pans.
The depth validity, cut, fast motion and neighbourhood rules can all
shorten history. Results below include both the new schedule and kernel.

## Checks

Use [quality.cpp](quality.cpp) in the same scene revision for both
passes. The oracle evaluates a regular grid afresh for every frame.
The metric is displayed luma in 8-bit levels. Delta is RMS change in
error between successive frames. The first six paths exercise the original
evaluation, 6 and 7 cross far and near exposed rock and 8 follows the
water-level view at its native aspect. Mode −1 includes 0 through 7.

```sh
make -f Makefile -f research/optics/quality.mk build/optics-quality
for path in '-1 4 640' '8 4 2194' '-1 4 1152' '8 3 1646' '7 4 912' '6 5 960'
do
    build/optics-quality $path
done
```

| Path / width | RMSE before → after | Edge RMSE | Delta |
| --- | --- | --- | --- |
| Glint / 640 | 4.162 → 4.173 | 10.402 → 10.448 | 5.417 → 5.447 |
| Far / 640 | 2.259 → 2.210 | 3.909 → 3.918 | 2.150 → 2.015 |
| Close / 640 | 4.296 → 4.031 | 4.661 → 4.377 | 5.941 → 5.496 |
| Water level / 2194 | 3.797 → 3.562 | 6.750 → 6.128 | 4.657 → 4.472 |
| Far / 1152 | 1.949 → 2.008 | 3.491 → 3.607 | 2.224 → 2.254 |
| Close / 1152 | 4.497 → 4.226 | 4.940 → 4.647 | 6.122 → 5.723 |
| Water level / 1646 | 3.732 → 3.541 | 6.546 → 6.016 | 4.400 → 4.309 |

Mean relative changes over the first nine paths were −3.2%, −3.0%,
−3.3% respectively, then −3.1%, −3.3%, −3.1% over the other eleven.
The extra far view at 960 also regressed (+.035, +.091, +.011).
These paths include subpixel aliasing in the oracle itself. They do
not establish optimality or predict all viewing conditions. The moving
silhouette check saw at most 1/255 outside the silhouette.

On a shared Radeon 780M, route 2 at 1920 pixels, four passes in ABBA
order of 140 frames each, resolve timings ranged 1.16–1.28 ms chase,
1.15–1.22 ms cockpit and 2.12–2.20 ms for glasses. Neither an increase
nor a speedup was clear across the three views. No history size,
descriptor, dispatch or sampling count changed.
