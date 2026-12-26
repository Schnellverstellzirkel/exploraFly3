# Airframe and pilot camera motion

The [Grumman glasses measurements and pilot model](GLASSES.md) cover
the current cockpit view. They include the evidence for editorial
reframing, separate windshield and horizon tracks, physical head
motion, a sensitivity test and the integrated replay results.

## Aircraft-mounted reference cameras

At 1024 × 576, typical high-frequency motion of fixed cockpit details in
the two reference clips was a fraction of a pixel. The largest common
half-second RMS in the first clip was **0.687 px during a runway pass**.
The median in the banking shot was **0.074 px**, dropping to 0.055 px from
39 to 43.8 seconds. The horizon still banks with the aircraft.

In [Journey](../../engine/journey.cpp) the actual body rates drive a
small, bounded change in orientation for the fin, port and starboard
cameras. The pilot also moves about the head pivot.
[RigStabilizer](../../engine/rhythm.hpp) acts before
projection. It adds no perpetual shake, horizon lock, phase-locked
propeller vibration, crop or image resampling. Chase and orbit retain
their own camera paths.

## Footage and scope

DVIDS credits both public-domain references to Airman 1st Class Anthony
Clingerman, 48th Fighter Wing. The appearance of U.S. Department of Defense
visual information does not imply or constitute DoD endorsement. See
[DVIDS conditions](https://www.dvidshub.net/about/copyright).

* [743229, F-15 GoPro B-Roll](https://www.dvidshub.net/video/743229/f-15-gopro-b-roll)
  is dated March 17, 2020. The source identifies the cockpit as an F-15C.
  The local file has 5,115 frames. The first rear-facing shot begins at
  frame 120, a second at 1,443, a view of another aircraft at 2,653 and
  the forward runway approach at 3,990. Black resumes at 4,995. I excluded
  the view of the other aircraft from the measurement of fixed hardware.
* [720624, F-15 GoPro B-Roll](https://www.dvidshub.net/video/720624/f-15-gopro-b-roll)
  is dated November 7, 2019. The 10,800 frames show a rearward view through
  the canopy, including a dark curved structural member with protruding bolts.
  No abrupt cut passed the detector in this clip.

Both local DVIDS derivatives contain one silent H.264 video stream,
1024 × 576 progressive, 60,000/1,001 frames/s. The original focal length,
mount stiffness, sensor readout, shutter duration, firmware, raw IMU stream
and electronic stabilization settings are unavailable. These are measurements
of apparent motion in the encoded images. They cannot establish airframe
acceleration, the camera's electronic mode, or a Wyvern S.4 vibration spectrum.

I inspected the actual shots and the short peak intervals with Video
Understanding. For the numerical pass FFmpeg supplies the native luma
plane directly to the C++ tools. [cuts.cpp](cuts.cpp) checks adjacent
mean absolute luma change at every seventh pixel in both directions. The
cut threshold is 16 codes. The minimum within-shot mean change is 0.117
codes and the even/odd medians for the measured shots differ by less than
0.06 codes. There is no obvious duplicated-frame cadence. Every other
measurement pass checks its sampled mean against the corresponding frame
of this scan to catch seek errors.

## Separating drift from vibration

[track.cpp](track.cpp) aligns 25 × 25 patches of rigid handles, braces,
fasteners and panel edges against the first frame of each interval. The
anchors are recorded in [measure.sh](measure.sh). The algorithm follows
the [inverse compositional alignment method](https://www.ri.cmu.edu/pub_files/pub3/baker_simon_2002_3/baker_simon_2002_3.pdf)
and [projection of linear appearance variation](https://publications.ri.cmu.edu/storage/publications/pub_files/pub4/baker_simon_2003_2/baker_simon_2003_2.pdf).
It precomputes the gradient matrix after removing constant and
template-proportional components for additive and multiplicative changes
in illumination. Prior displacements only initialize the next solve.
A fixed reference prevents cumulative integration drift.

Interpolation affects small-displacement estimates, as discussed in
[recent vibration correlation work](https://www.sciencedirect.com/science/article/pii/S0030399225005493).
The primary fit uses separable cubic interpolation. A separate bilinear
tracker changes the median-anchor filtered trace by 0.0016 to 0.0064 px
RMS across the six intervals on common valid frames. That sensitivity
covers interpolation alone. Compression, reflections, occlusion,
rolling shutter and local deformation introduce other uncertainties.

[stats.py](stats.py) requires normalized correlation ≥ 0.80. It filters
each continuous valid run separately with a third-order Butterworth
high-pass at 5 Hz in [forward and reverse passes](https://docs.scipy.org/doc/scipy/reference/generated/scipy.signal.sosfiltfilt.html).
Amplitude at the cutoff is one half. It discards 15 samples at either
end, then takes all overlapping 30-frame windows, about 0.5005 seconds.
At least three patches must be valid throughout each window. For
filtered vectors dᵢ, define

```text
E = mean over anchors and frames of |dᵢ|²
C = mean over distinct anchor pairs and frames of dot(dᵢ, dⱼ)
common RMS = sqrt(max(C, 0))
disagreement = sqrt(max(E − C, 0))
```

A shared translation contributes to C. Independent zero-mean measurement
errors cancel in expectation, while shared compression artifacts may
survive. Real rotations or spatially varying deformations can contribute
to disagreement. It is a consistency check, with no claim of a confidence
interval. The overlapping windows are strongly dependent.

### Rear and forward cockpit views in 743229

All displacements below are radial pixels at the encoded resolution.
The final two columns give the time of the largest common RMS and the
interval of window centres continuously exceeding half that maximum.

| View | Eligible windows | Median | p95 | Maximum | Median disagreement | Peak time, s | Half-height span, s |
|---|---:|---:|---:|---:|---:|---:|---|
| Takeoff | 1,264 | 0.089 | 0.318 | 0.687 | 0.050 | 5.764 | 5.280–6.248 |
| Bank | 902 | 0.074 | 0.229 | 0.334 | 0.052 | 29.705 | 28.987–30.188 |
| Approach | 946 | 0.163 | 0.484 | 0.621 | 0.085 | 81.423 | 80.439–82.324 |

Removing each anchor in turn and comparing on common time support left
all three peak times unchanged. Peak magnitudes ranged over 0.648–0.718,
0.332–0.337 and 0.563–0.684 px respectively. This test retained 534
windows in the bank and all eligible windows in the other two shots.

The two runway peaks occur as markings pass through the view. The camera
does not show wheel contact. At 16.7–23.8 s, after lift-off, the takeoff
median is 0.091 px with a 0.130 px maximum. With an 8 Hz cutoff the three
shot medians become 0.057, 0.040 and 0.159 px. At 15 Hz they become
0.039, 0.024 and 0.154 px. The runway bursts survive the 15 Hz cutoff,
at 0.671 and 0.586 px maximum. The bank maximum falls to 0.074 px.

The strongest Hann periodogram bins of the mean patch trace at the
5 Hz-filtered peaks are near 24, 8 and 20 Hz respectively. A 30-frame
window gives only about 2 Hz resolution. The Nyquist frequency is
29.97 Hz, and a higher physical frequency may alias into any of these
bins. There is no evidence for a specific propeller, turbine or
structural resonance in a different aircraft.

### Long banking view in 720624

[arch.cpp](arch.cpp) measures the x coordinates of the two edges of
the curved canopy member at image row 240. A signed contrast detector
finds edge candidates in 353 rows. Each edge has its own robust cubic
fit to x as a function of y. The left fit only bounds the right search
region. Each frame is independent in time. Support, residual, slope
agreement and separation checks accept 8,718 of 10,800 frames. After
filter padding, 8,242 samples remain. Results describe those intervals.
Glare and poor contrast exclude some manoeuvres.

* The left edge spans 201.1–328.7 px at the first and 99th percentiles.
  Its local tangent from vertical spans 3.85–24.70 degrees. This slow
  change in composition is much larger than the rapid fluctuations.
  The apparent tangent includes distortion and changes in where the
  fixed row intersects the arch.
* The filtered edges correlate at 0.978. Across 7,836 eligible windows
  the common **horizontal** RMS median is 0.161 px, p95 0.305 and maximum
  0.496 px at 50.142 s. Median disagreement is 0.035 px. At 8 and 15 Hz
  the medians are 0.135 and 0.104 px.
* Relaxing and tightening the fit checks gave medians of 0.1622 and
  0.1625 px. The maximum varied from 0.449 to 0.503 px and changed
  timestamp as the eligible intervals changed. The central value is
  more robust than the extreme for this clip.
* Fixed-reference bolt tracking provides a separate check on the edge
  detector. At a fixed row the first-order horizontal motion is
  `dx − (dx/dy) × dy`. Interpolating the two bracketing bolts to that
  row gives the following agreement with the right edge. The short
  windows end before large pose changes spoil the original templates.

| Frames, inclusive | Matched samples | Correlation | RMS difference, px | Radial bolt median RMS, px |
|---|---:|---:|---:|---:|
| 0–111 | 82 | 0.993 | 0.033 | 0.199 |
| 2,998–3,159 | 132 | 0.972 | 0.033 | 0.124 |
| 7,993–8,149 | 127 | 0.970 | 0.039 | 0.158 |

## Can the clips establish electronic stabilization?

[horizon.cpp](horizon.cpp) measures vertical movement of the distant
skyline in three 80-column strips at each 743229 runway event. The middle
strip covers x = 232…311. The cockpit value is the median across hardware
patches of each frame's filtered vertical displacement. The table uses
the same 30 frames as the radial peaks above.

| Peak time, s | Cockpit RMS, px | Skyline RMS across strips, px | Middle strip RMS, px | Middle strip minus cockpit RMS, px |
|---|---:|---:|---:|---:|
| 5.764 | 0.389 | 0.102–0.147 | 0.102 | 0.384 |
| 81.423 | 0.318 | 0.055–0.067 | 0.055 | 0.315 |

The skyline is visibly steadier in the encoded view than relative to
the cabin. Over the surrounding five-second samples, the median ratio
of skyline RMS to skyline-minus-cabin RMS is 0.264 over 241 eligible
windows and 0.430 over 198, with at least 80% central strip support.
This is compatible with stabilization. Nearby translation, mount
movement, airframe flex, roll, parallax and unequal spatial positions
can also change the ratio. It is **not a measurement of EIS gain**.

[GoPro's explanation of HyperSmooth](https://gopro.com/en/bg/news/hero7-black-hypersmooth-technology)
describes the crop and rolling-shutter correction used by one camera
generation. [Gyroflow's metadata notes](https://github.com/gyroflow/docs.gyroflow.xyz/blob/main/technical-details/gyroflow-protobuf.md)
describe the correction transforms needed to undo electronic
stabilization. The delivered MP4s provide none of those transforms.

## Live camera response

[Gyroscope-based stabilization](https://graphics.stanford.edu/papers/stabilization/)
motivates using orientation data directly. [Bell et al.](https://research.nvidia.com/sites/default/files/pubs/2014-09_A-Non-Linear-Filter/bell_troccoli_pulli_eccv2014.pdf)
address the problem of preserving intentional motion. [Liu et al., CVPR 2026](https://openaccess.thecvf.com/content/CVPR2026/papers/Liu_No_Labels_No_Look-Ahead_Unsupervised_Online_Video_Stabilization_with_Classical_CVPR_2026_paper.pdf)
investigate online stabilization when only images are available. Here
the simulation supplies the body angular rates before rendering, so a
causal orientation correction needs no optical flow, frame buffering or
warp pass.

The state is a lag in body rates and a small rotation vector in body
coordinates. For input angular velocity ω, slow pole a = 1/0.32 s and
fast pole b = 1/0.024 s, the local equations are

```text
lag'   = −a lag − ω'
angle' = lag − b angle
camera correction = angle / sqrt(1 + |angle|² / limit²)
limit = 0.45°
```

The implementation integrates a linear rate ramp over each fixed step.
For u = pole × dt the needed coefficient is `(1 − exp(−u)) / u`.
An eighth-degree series handles the 240 Hz tick and its fractions
without cancellation, with a truncation bound below 4.1 × 10⁻¹⁴.
Longer steps use expm1. Applying the correction in world coordinates
rotates the lens basis about the existing eye. This preserves manual
pan, projection offsets and the mount's actual position.

These are design parameters. For small single-axis rotations the
orientation transfer is `H(s) = 1 − s²/((s+a)(s+b))`. The two poles
preserve a constant turn after settling. The tradeoff is mild low
frequency gain. At 0.25, 1, 5, 10, 20 and 25 Hz, the simulated amplitude
ratios were 1.015, 1.049, 0.858, 0.594, 0.339 and 0.277. The vector limit
keeps large commanded turns bounded. At the game's rectified horizontal
field of view of 92°, the focal scale is 494.43 px at width 1024. A
0.10 px centre displacement is equivalent to 0.0116° of pitch or yaw.
The limit maps to 3.88 px at the centre, with different motion toward
the edges. These conversions use the virtual lens only.

```cpp
// On launch or a new flight
fly::RigStabilizer rig{airframe.rates};

// After each 240 Hz simulation step
rig.advance(airframe.rates);

// After building the rigid camera, before temporal sampling
auto displayRig = rig;
displayRig.advance(predicted.rates, timeline.lead());
scene.camera = displayRig.apply(scene.camera, scene.aircraft.axes);
```

Use the same prediction interval and aircraft pose as the renderer.
If rendering the latest tick, apply the persistent rig directly.
A display-only prediction must never feed back into the physics state.
For an exact replay, the six doubles in `rig.memory()` accompany the
checkpoint's existing body rates. Use `RigStabilizer{rates, memory}`
when restoring a snapshot. Saving the final capped angle alone would
lose the response to the next input.

## Verification and limits

[tests/rhythm.cpp](../../tests/rhythm.cpp) passed with GCC 13.3 and
Clang 18.1, and with GCC address and undefined-behaviour sanitizers.
The largest rotation error against a closed-form constant-acceleration
ramp was 2.92 × 10⁻¹⁷ rad. Splitting every interval 27/73 changed the
body-camera result by at most 2.32 × 10⁻¹⁷ rad. Tests cover a pause, constant rates,
reset, extreme rates, nontrivial mount orientations, handedness and
sine response. In the actual flight controller with a 60.46°/s peak
body rate, the correction peaked at 0.409°. Steady trim began at zero.
An additional 2,048 snapshot and resume trials preserved the lag, raw
angle and exposed correction on the next step exactly.

[continuity.cpp](continuity.cpp) exercises the actual recording and
playback API with the Oldedalen route. Starting a recording 48 ticks
into a roll originally caused a 0.69811° peak difference between the
live and replayed camera, despite identical aircraft motion. This test
checks the unadvanced and fractional cameras, repeated sampling, mount
changes and a route restart. The integrated EFT3 replay now passes for
both fresh and mid-turn starts, each with 721 tick poses and 720
fractional predictions, within 10⁻¹⁰ degrees.

On the Ryzen 7 7840HS, pinned to logical CPU 14, GCC 13.3 with the
project flags, 129 batches of 2,048 iterations gave the following
nanoseconds per operation. Quantiles describe batch means and include
the loop and result consumption. They are sensitive to host scheduling.

| Operation | p50 | p95 | p99 |
|---|---:|---:|---:|
| Input sample only | 0.68 | 0.69 | 0.70 |
| Physics advance and rotation read | 6.24 | 7.89 | 9.02 |
| Physics advance and camera apply | 38.20 | 41.51 | 54.37 |
| Fractional prediction and camera apply | 56.19 | 59.22 | 61.25 |

Persistent state occupies 72 bytes. The predictor uses a value copy,
with no heap allocations or additional GPU resources or dispatches.
Whole-frame GPU time was outside this CPU-only test.

[routes.cpp](routes.cpp) also exercised six neutral 60-second routes
at 240 Hz with the project's wind and flight model, sampling all four
original rigid mount geometries at 60 Hz. This test remains a baseline
for the pilot model. The December 26 run at 12:35 UTC used
Oldedalen, Geiranger bend, Storr coast, Oldevatnet, Vatnedalsvatnet
and Quiraing. Route and wind revisions affect these numbers. A fixed
airframe-relative ray through pixel (272, 486) was reprojected in the
corrected camera at 1024 × 576. Across all 24 series the 5 Hz high-pass
radial half-second RMS was **0.0120 px median, 0.0267 px p95 and
0.0432 px maximum**. The high-pass RMS of the world-space optical-axis
vector scaled by focal length was 0.832–0.857 times the rigid value.
The peak angular correction was 0.0821°.

The neutral game flights are substantially quieter than the F-15
measurements. For the linearized transfer, `|1 − H(iω)| ≤ 1`. Increasing
filter strength alone cannot create vibration absent from the incoming
body motion. A measured airframe and mount response would be needed to
model the missing structural contribution. The F-15 clips do not
justify driving it with the Wyvern propeller phase. The neutral route
test exercises the camera geometry only and excludes image compression,
lens aberrations, pixel sampling and temporal reconstruction.

Route tests use adapted DTM 10 data © Kartverket
([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), [sources and changes](../../assets/SOURCES.md))
and Skye elevation adapted from NASA JPL
[NASADEM HGT V001](https://doi.org/10.5067/MEaSUREs/NASADEM/NASADEM_HGT.001)
([regional processing](../regions/README.md)).

## Reproduction

Run from the repository root. The footage analysis uses local silent
DVIDS derivatives in `.cache/footage/`, FFmpeg 6.1.1, NumPy 2.5.3 and
SciPy 1.18.1. No footage or rendered images are included in this study.
The input SHA-256 values are

```text
9eaaf20c935d2b88d3ab3b2f10ac9b744f4a457510910092a7881d0d4db9aa87  743229.mp4
77cfcdf62c6c2a6c0d1dfbb52829c1e178fe29a52d61396af37e0f08ff121afa  720624.mp4
```

```sh
research/rhythm/measure.sh
python3 research/rhythm/stats.py
```

The analysis script automatically uses this workspace's CPU reservation
wrapper when present. A full second decode reproduced the original
shot and arch tables at displayed precision. The separate runtime
tests need no video files.

```sh
make -s -j2 -f Makefile -f research/rhythm/lab.mk BUILD=build-rhythm \
    build-rhythm/rhythm build-rhythm/rhythm-routes build-rhythm/rhythm-continuity
taskset -c 14 build-rhythm/rhythm --bench
mkdir -p .cache/rhythm
build-rhythm/rhythm-continuity
build-rhythm/rhythm-routes assets/olden.efh assets/fjord.efh assets/skye.efh \
    > .cache/rhythm/routes.csv
python3 research/rhythm/stats.py --routes
```
