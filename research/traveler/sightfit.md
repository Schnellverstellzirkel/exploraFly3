# The approach in world coordinates

Review the [original glasses sequence](https://youtu.be/SvJ_o_QdmI0?t=118)
from 118 up to 149 s at 1920×1080. The earlier
[runway solution](trajectory.md) kept the threshold remarkably steady.
Several other objects suggested a pose error. Over 35 measured roof corners
the median horizontal miss was 9.25 pixels. The right-hand ridge lay
more than ten pixels low at the start. At the end of the sequence the
aircraft rose about 32 cm off both wheels as the paint became hard to see.

## Evidence and model

A runway contour is a strong constraint across its edge and weak along
it. The [CMU runway study](https://mscvprojects.ri.cmu.edu/2026teamf6/methods-and-results/)
discusses the ambiguity between aircraft heading and ground track.
Use the runway, a cross fence, taxiways, distant terrain and thousands of
multi-view points together. The 930 poses share one metric survey. Preserve
the [camera inside the cabin](rig.md), the [shaft](rotor.md) and their
timing. The result changes just the first six floats in each 16-float
record. All fitting and visibility tests below run offline.

* [sightlines.py](sightlines.py) seeds corners outside the swept blades,
  cabin and captions. Track through successive images in both directions
  with pyramidal Lucas–Kanade flow. Reserve entire tracks near the
  [independent roof and localizer measurements](checks/README.md).
  Of the remaining tracks, 4,285 enter the fit and 932 provide a check.
* [sightmarks.py](sightmarks.py) traces slant range to the highest terrain
  by bearing and finds the bright sky transition. Horizontal distance
  to a visible ridge varies enormously. The 10th and 90th percentiles
  of the sampled ranges were 2.0 and 17.9 km. As in
  [AeroMap3D](https://arxiv.org/abs/2607.14009), near structures can
  interfere with a terrain-only match. Allow outliers, reduce the range
  estimate near the ground and give the paint more weight as it approaches.
  Follow both sides of each visible taxiway and the upper fence edge to
  limit bias from cast shadows. Reserve groups of adjacent bearings,
  taxiway stations and fence sections.
* [sightfit.py](sightfit.py) solves jointly for bearings, inverse ranges
  and all 5,580 pose variables. A fixed triangulation would retain errors
  from the first trajectory, a problem studied in
  [pose refinement from coarse priors](https://arxiv.org/abs/2608.21008).
  Refit each point in its local tangent plane and eliminate its three
  variables with a Schur complement. Retain the cross-frame terms. Reduce
  the robust error scale over the solve. Nearby features get a soft
  elevation constraint with tighter uncertainty over the surveyed paint.
  A fixed [readout model](../optics/field.md) accounts for motion within
  exposures. [Rolling shutter self-calibration](https://arxiv.org/abs/2608.01509)
  illustrates the coupling between projection and motion.
* Regularise the [aircraft centre and attitude](../../engine/traveler_body.hpp).
  [Continuous-time visual-inertial odometry](https://arxiv.org/abs/2109.09035)
  uses derivatives of motion. Here there is no independent inertial record.
  Penalise excessive acceleration, jerk and sideslip, and compare the
  displacement between exposures with integrated velocities estimated
  from the same 15-sample quadratic stencil used on takeover. Separating
  the two frames lets a quick head turn coexist with smooth flight.
* Infer contact from the first time each main tyre reaches the mesh in
  the earlier fit. Assume each main remains supported thereafter. Estimate
  residual lift from airspeed and incidence and distribute the remaining
  load across the main springs at 72 kN/m with a nominal mass of 800 kg.
  Use the resulting travel as a soft height constraint. Ground speed is
  a proxy for airspeed. The sequence cannot establish a unique wheel load,
  true wind, airborne trajectory or pilot input.

## Checks against the film

The versions at `56196c0`, `118a3ce`, `558d929` and `850d18f` contained
the same input track. First compare unscaled crops from the two older
builds and the fit in `558d929` with the recording. At 13 s the median
skyline miss across 15 reserved bearings was 3.93, 3.90 and 1.56 px.
At 24 s, with trees interrupting the skyline, the corresponding errors
across 13 bearings were 0.97, 0.92 and 1.73 px. These are isolated
captures and other rendering changes separate the versions.

For a controlled test, render the full 930 frames twice in `558d929`,
changing only the track. Use the same native columns in the three films
and measure the edge in each independently. Compare only features
measurable in all three. For movement, take the signed median error each
frame with three or more matches and difference the medians across the
specified gap. Values below are absolute pixels. The centreline test uses
the horizontal centre of contrast across the dashes. Paint also entered
the fit, and worn stripes provide fewer clean observations.

| Measurement | Matched | Earlier median / p90 | Fitted median / p90 |
| --- | ---: | ---: | ---: |
| Skyline height | 12,309 | 3.99 / 10.83 | 1.47 / 3.77 |
| Height change over one frame | 929 | 0.42 / 2.17 | 0.29 / 0.98 |
| Height change over 13 frames | 917 | 0.88 / 3.66 | 0.43 / 1.48 |
| Height change over 60 frames | 870 | 1.70 / 5.24 | 0.61 / 2.47 |
| Centreline position | 2,827 | 2.02 / 5.84 | 2.09 / 5.52 |
| Centreline change over 7 frames | 83 | 0.96 / 2.17 | 0.88 / 2.79 |
| Centreline change over 13 frames | 68 | 1.04 / 2.98 | 1.13 / 2.76 |

Over 31,377,810 visible pavement samples the mean absolute luma error
rose from 4.342 to 4.423 codes. The flare remains difficult. Reinforcing
the nearby paint reduced this penalty from 0.113 to 0.081. The median
of eleven segment GPU medians on Radeon 780M with capture included was
7.22 ms before and 6.86 ms after. Run variability limits this comparison.
The runtime cost and 59,520-byte format of the track are unchanged.

### Geometry held outside the solve

Report absolute projection errors on the original video. A held-out
point can estimate its own position from its track during scoring. It
has no influence on the pose. Samples in one clip are correlated. These
are checks used during development with no independent position telemetry.

| Measurement | Samples | Earlier median / p90 | Fitted median / p90 |
| --- | ---: | ---: | ---: |
| Roof corners x | 35 | 9.25 / 15.67 | 5.50 / 11.69 |
| Roof corners y | 35 | 2.57 / 9.28 | 3.35 / 5.30 |
| Localizer highlights x | 37 | 2.83 / 4.04 | 1.19 / 2.28 |
| Localizer highlights y | 37 | 3.41 / 4.42 | 3.06 / 3.91 |
| Terrain silhouette | 12,440 | 4.22 / 10.84 | 1.72 / 4.26 |
| Taxiway profiles | 33,344 | 6.95 / 9.92 | 2.99 / 5.66 |
| Fence profiles | 5,204 | 5.82 / 7.98 | 1.06 / 4.41 |
| Static features x | 15,207 | 0.65 / 2.71 | 0.65 / 2.57 |
| Static features y | 15,207 | 0.46 / 2.41 | 0.37 / 1.58 |

The original [short-baseline bearing check](trajectory.md) at a
13-frame gap has 631 valid pairs. Its p90 vertical residual falls
from 1.56 to 1.21 px at image centre. Horizontal p90 increases from
4.48 to 4.91. With the terrain range prior these change from 0.97 to
0.56 and 3.28 to 3.81 respectively. In the first seven seconds the
roof moves from about ten pixels right of its projection to nine left.
A separate row of trees on the right can be 10–20 px left of projection
at 7–12 s. Survey offsets, variable depth and the
[limits of a single focal calibration](../video/glasses.md) all matter.
A fixed 2.5% horizontal scale reduction suggested by the tree row would
also shrink the 1,600-pixel threshold pattern by 40 pixels at 17 s,
where the outer paint edges already land within a few pixels.

### Flight and gear

Check all 7,440 simulation ticks using the C++ body transform, the
survey collision mesh and the recorded handover derivatives. With
the new motion the first main loads at 26.800 s and the other at
28.175 s. Both remain supported to the end. The previous track had
both tyres clear by 28.521 s. The peak bank falls from 12.69° to
11.71°, peak angular acceleration from 67.25 to 65.10°/s², peak
acceleration from 3.83 to 3.61 m/s² and inter-key jerk from 20.08 to
11.34 m/s³. Speed spans 27.64–44.56 m/s. Over 300 ms, p95 disagreement
between motion integrated from end velocities and actual displacement
falls from 32.55 to 19.77 mm.

Run the flight and gear suites from `850d18f` on both tracks. All 930
neutral releases, 140 braking runs and 140 go-arounds pass on each.
Loaded starts increase from 52 to 126, so their distributions cover
different portions of the roll. Position and forward direction error after
one frame at p95 fall from 4.39 mm and 0.102° to 1.28 mm and 0.086°.
The maximum first step error with gear enabled falls from 62.1 to 30.9 µm
and 41.7 to 20.7 µrad, and reported peak load falls from 2.56 to 1.27 g.
A separate neutral handover at every 240 Hz tick gave a worst first
step of 33.7 µm and 12.5 µrad against the free-flight tangent, compared
with 39.8 µm and 12.4 µrad before. These checks cover gameplay plausibility.
This reconstruction is unsuitable for navigation.

## Reproduce

Use the [local source](README.md) at 1920×1080 with Python, NumPy,
SciPy, OpenCV, laspy, tifffile, zstd and FFmpeg. Use the cabin geometry
and the ground and site assets from `558d929` with the research scripts here. The original source and
temporary extraction stay local. The top 180 rows are outside the
ground tracking area. Repeated numerical solves can vary slightly.
A repeat with the same observations differed by at most 1.5 mm and
8 µrad in pose.

```sh
d=.cache/sightfit
mkdir -p "$d"
git show 558d929:assets/kerrville.track > "$d/base.track"
make -f Makefile -f research/traveler/lab.mk build/survey-exterior build/survey-motion
build/survey-exterior "$d/base.track" "$d/cabin.mask"
ffmpeg -v error -ss 118 -i "$SOURCE" -an -frames:v 930 \
    -vf 'extractplanes=y,crop=1920:900:0:180' -pix_fmt gray -f rawvideo "$d/ground.y"
set -- "$d/ground.y" "$d/cabin.mask" "$d/base.track" "$d"
python3 research/traveler/sightlines.py "$@"
python3 research/traveler/sightlines.py "$@" --sky
python3 research/traveler/sightmarks.py "$@"
python3 research/traveler/sightfit.py "$@" "$d/new.track"
python3 research/traveler/sightfit.py "$@" assets/kerrville.track --check
build/survey-motion "$d/new.track"
```

Export both films with the corresponding track installed in the game
assets. Keep render code, resolution, simulation time and capture history
identical. The measurements used 3-second segments named `clip0.mp4`,
`clip3.mp4` through `clip30.mp4` in each folder. After the first segment,
start 0.2 s early and include those six extra frames. The last segment
is 1.2 s including this pre-roll. The scorer also accepts two single
31-second exports.

```sh
build/fly --airfield --single --mute --start 0 --seconds 31 \
    --size 1920x1080 --fps 30 --film "$d/fitted.mp4"
python3 research/traveler/sightscore.py "$d/ground.y" "$d/cabin.mask" \
    "$d/base.track" "$d/sites.npz" "$d/prior.mp4" "$d/fitted.mp4"
```

Finally run the flight and gear tests in a build containing the
`850d18f` gameplay code with the selected track in its assets.

```sh
make -f Makefile -f research/traveler/flight.mk build/traveler-flight-test build/traveler-gear-test
build/traveler-flight-test
build/traveler-gear-test
```
