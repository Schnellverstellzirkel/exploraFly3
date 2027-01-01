# Rigid eye motion with a scanning rotor

In the [pilot's first turn](https://youtu.be/SvJ_o_QdmI0?t=121)
two fasteners move left relative to the old deck projection. The
[wider search](eye_parallax.md) found that pose was a stronger predictor
than the lens, scan time or whole-deck response to flight loads. This
test changes the same cabin-to-eye transform for every part of the
aircraft, subject to the known upper bearings and rigid propeller axis.
The eye path in world coordinates stays byte identical.

## Measurement

Add [signed edge distances](eye_edges.py) to the [first survey](eye_pose.md).
Sample the rim, side and foot of the compass housing along projected
normals, avoiding the rotating card. At the instrument shelf use the aft
[brightness crossing](brow.py). This gives 33,995 case and 6,969 shelf
observations. Fit every second profile and score all of them.

[Zhang et al.](https://arxiv.org/abs/2608.01509) discuss the coupling of
motion and scan calibration. A [propeller](rotor.md) is particularly
sensitive to angular timing. With the new cockpit observations and fixed
rotor timing, the median / p90 blade centre error over all exposures rose
from 0.69 / 2.26 to 1.12 / 3.17 px. Allowing a smooth correction of phase
and the two effective scan slopes gave 0.61 / 1.92 px. The corresponding
tip errors were 3.41 / 12.42, 3.35 / 13.11 and 3.39 / 13.22 mm.

[Fit the quantities together](eye_joint.py) with cubic splines at ten
exposure intervals for the eye and three for the rotor. Use the same
knot spacing throughout the shot. Preserve the angular speed residual
relative to the derivative of phase. The largest change to the old
speed is 0.83 rpm. The median horizontal scan gradient moves from
−12.83 to −12.86 ms per focal length. These are effective values on a
stabilized video. The [ambiguity in the number of turns](rotor.md)
remains. Neither the shutter duration nor the lens model changes.

The static bearings and relative depths are nuisance parameters. Let
the case observations share a common depth adjustment with 0.8% scatter.
Penalize movement of the two screw and two rail bearings at every
exposure, including when cropped. This last constraint reduced the
held-out screw p90 from 3.33 to 1.37 px in trials that also varied
the arch weights. Use a soft L1 loss for the wide lower search and a
Cauchy loss elsewhere. We tried several weights and temporal penalties
on this flight, so these checks describe interpolation on the same
recording. They do not measure performance on new flights.

## Whole seconds withheld

Withhold one second out of every three from both fits and rotate the
omission through the whole film. Compare on the same wide measurements
using the [earlier fit](eye_solve.py) as the baseline. Numbers are
median / p90 absolute native pixel errors. Deck X includes the aerial,
receiver, cable and fasteners. The turn covers seconds 2 through 6.

| Observation | Count | Narrow fit | Joint fit |
| --- | ---: | ---: | ---: |
| Deck X | 3,649 | 1.70 / 7.46 | 1.41 / 4.52 |
| Turn deck X | 207 | 11.49 / 14.83 | 8.03 / 11.10 |
| Windshield joint | 40,170 | 0.62 / 2.23 | 0.58 / 1.83 |
| Shelf | 6,969 | 1.31 / 3.30 | 1.11 / 2.83 |
| Overhead screws | 1,734 | 0.71 / 1.28 | 0.73 / 1.37 |
| Seal | 81,197 | 0.33 / 1.54 | 0.34 / 1.71 |
| Side return | 34,267 | 0.77 / 3.22 | 1.04 / 3.79 |
| Case edges | 33,995 | 0.87 / 2.60 | 0.96 / 2.60 |
| Engine cover | 42,449 | 1.18 / 4.07 | 1.49 / 4.51 |
| Blade centres | 32,706 | 0.69 / 2.27 | 0.83 / 2.44 |

The worst increase on a held-out screw is at frame 389, from 1.05 to
1.89 px. At frame 502, the mean blade centre error rises from 0.99 to
2.29 px over 29 crossings. Require at least 12 crossings to compare
frames. Render both held-out tracks as continuous native video and
inspect the original pixels around each feature.

| Frame | Crop x, y, width, height | Held RGB MAE | All-frame fit RGB MAE |
| --- | --- | ---: | ---: |
| 389 | 932, 0, 204, 114 | 5.06 → 5.16 | 5.15 → 5.24 |
| 390 | 720, 45, 214, 148 | 5.13 → 5.18 | 5.21 → 5.20 |
| 466 | 1491, 566, 214, 271 | 6.52 → 6.81 | 6.13 → 5.90 |
| 502 | 863, 353, 204, 267 | 6.77 → 7.36 | 6.78 → 6.80 |

The all-frame solution still misses the two deck fasteners. Refit each
3D point by robust triangulation and compare second 3 again. Inner X
moves from −10.7 to −4.6 px and outer X from −23.7 to −14.9 px,
observed minus projected. The independent [third screw](cabin.py)
from the 720-line copy worsens from 0.50 / 0.94 to 0.65 / 1.28 px
over 524 sightings. The four strongest [latch](latch.md) corners
change from 0.64 / 1.51 to 0.88 / 1.57 px over 164 measurements.

## Native flight replay

Use the same build at `9342632` and change only the track. Compare
its track with the one in `82d792c` over all 930 native frames. Keep the same
[short segments and decode](eye_pose.md#what-changed-in-the-game) and
[baseline geometry labels](gaps.md) for both exports. Errors are
8-bit codes. Temporal MAE compares consecutive Y′ differences.

| Region | RGB MAE | Temporal MAE |
| --- | ---: | ---: |
| Receiver | 22.665 → 22.071 | 17.870 → 17.787 |
| Joint | 30.714 → 28.810 | 24.384 → 23.396 |
| Lip | 24.983 → 22.475 | 20.983 → 19.152 |
| Seal | 11.026 → 10.979 | 5.126 → 5.099 |
| Compass | 15.002 → 15.213 | 9.131 → 9.289 |
| Panel | 11.826 → 12.483 | 7.730 → 8.123 |
| Side reveal | 17.337 → 17.557 | 11.980 → 12.070 |
| Blade and sweep | 7.146 → 7.088 | 6.056 → 5.985 |
| Outside | 6.721 → 6.715 | 2.662 → 2.649 |
| All unmasked pixels | 7.992 → 7.974 | 3.777 → 3.760 |

RGB PSNR rose from 25.684 to 25.733 dB. RGB MAE fell on 644 frames.
It rose most on frame 331, from 8.01 to 8.17. In the 385 × 177 crop
starting at (823, 903), the five frames centred there show the dark
trim separating from the recorded edge. MAE rises from 10.35 to 12.16.
The two [historical stills](eye_pose.md#what-changed-in-the-game)
at seconds 13 and 24 give pooled MAE 9.573 on `56196c0` and 9.575 on
`118a3ce`. The current video pair gives 7.326 and 7.366 on those frames.
Many build changes and film compression separate the old stills from
the new video. The aggregate benefit of the track alone is small. A second paired replay
on the newer integrated build `82d792c` gave 7.989 → 7.971 RGB MAE and
3.765 → 3.749 temporal MAE.

On [common ground probes](sightscore.py), runway luma MAE was 4.576 →
4.573 over 31.26 million samples. Centreline p90 went from 6.15 to 6.12 px
on 1,874 samples, skyline p90 from 5.91 to 5.99 px on 12,305 samples.
Thirteen-frame skyline drift p90 was 1.54 → 1.57 px. The world projection
stays fixed but compression, moving shadows and cabin coverage can change.
Capture on a shared Radeon 780M gave a median of segment medians of
11.70 → 11.85 ms. The two runs use identical runtime code.

## Motion and handover

Peak eye displacement is 4.67 mm and peak relative rotation 0.472°.
All 7,440 ticks passed the [motion checks](motion.cpp). Peak bank changed
from 11.703° to 11.684°, sideslip from 3.536° to 3.662° and angular
acceleration from 64.12 to 61.73°/s². The first sustained wheel load
stayed at 26.7958 s and the second moved two ticks earlier to 28.1667 s.
Loaded [gear handovers](gear.md) stayed at 1.29 mm and 0.086° at p95
against the next exposure. All 14,871 [seat cuts](seat.md) passed.
Cabin clearance stayed at 108.9 mm. All 2,193 lower cabin and 957 roof
[visibility probes](deck.md) remained covered.

## Reproduce

Start with the same `$D/eye.npz` and `$D/start.track` from the
[initial solve](eye_pose.md#reproduce-the-fit) and `$D/wide.npz`
from the [parallax study](eye_parallax.md#reproduce). Use one continuous
holdout track for each replay, including warm-up. Fold number equals
the integer second within the 31-second window modulo three.

```sh
git show 9342632:engine/traveler.cpp > "$D/shelf.cpp"
python3 research/traveler/eye_edges.py "$SOURCE" "$D/start.track" "$D/edges.npz" \
    --source "$D/shelf.cpp"
python3 research/traveler/eye_joint.py "$D/eye.npz" "$D/wide.npz" "$D/edges.npz" \
    --fold-tracks "$D/held"
python3 research/traveler/eye_joint.py "$D/eye.npz" "$D/wide.npz" "$D/edges.npz" \
    --export "$D/joint.track"
```
