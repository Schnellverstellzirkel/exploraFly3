# Tracking the glasses within the Traveler

Watch the first turn and the late glance in [the pilot's video](https://youtu.be/SvJ_o_QdmI0?t=118).
During the first second, the middle of the [windshield joint](foot.md)
moves about five native pixels relative to the [earlier cabin fit](rig.md).
The [overhead fasteners](rig.md#reproduce) track much more closely.
We tested how much of this disagreement a single rigid camera can explain.

## Separate motion from projection

Use the full 930 frames at 1080p30. [eye_survey.py](eye_survey.py) projects
30 stationary details from a reference bearing and approximate depth.
Resample each small patch in its local projected frame. Correlate against
the original luma within ±14 px and interpolate the peak. Keep 16,777
observations clear of the publisher graphics. This local search can miss
large excursions, particularly at the lower right during the first turn.
Sample the seal, flange, side return and engine
cover along their projected normals. At the windshield foot use the
[measured transition](foot.py) every ten stations. Only a corner contributes
two coordinates. The tangent of a smooth edge is poorly determined.

[Zhang et al.](https://arxiv.org/abs/2608.01509) couple readout, camera
motion and calibration. Here the [moving propeller](rotor.md) gives an
independent readout estimate. Keep that readout for the pose fit. To
test the optics separately, hold poses fixed and free common focal scale,
aspect, both principal coordinates, radial distortion and the amount of
residual scan motion. Subtract the corresponding change in nominal
bearing at the reference eye so this test does not just measure its own
shape prior. [Wadenbäck et al.](https://arxiv.org/abs/2508.21190) examine
the difficulty of estimating distortion alongside image transformations.

The radial displacement at a 960 px radius was +2.87 px from the upper
features and −34.59 px from the lower ones. The combined estimate was
+1.96 px. These are local sensitivities on an existing trajectory, with
strong correlations between parameters. The lower view has far fewer
persistent corners. Keep the [centred square-pixel projection](../video/glasses.md)
at 1,575 px. A trial allowing a smooth change of focal length also
displaced the blade centres and gave no consistent advantage.

## One moving eye

[Eye pose and static structure](eye_solve.py) are estimated together.
[Kyriazis](https://arxiv.org/abs/2608.21008) describes bias when poses
are refined against geometry recovered from the same uncertain pose
prior. Allow each feature to adjust its reference bearing and inverse
depth during fitting. Keep the original geometry in the engine.

* Apply a small rotation and translation to the cabin transform in
  camera coordinates. Express these six corrections as cubic splines
  with knots every seven exposures. [Continuous-time spline odometry](https://arxiv.org/abs/2109.09035)
  illustrates the use of motion derivatives. Here the source has no
  inertial record. Penalize the velocity and acceleration of the change
  to the existing track. Keep the fasteners and visor rail close to
  their earlier projections.
* Freeze scan offsets during linearization and recompute them for the
  corrected projections when scoring. Constrain the much longer
  sightlines to 32,706 blade centre samples and 904 tips using the
  existing shaft, scan and phase. Downweight outliers with a Cauchy
  loss, narrowing its scale over five sparse solves.
* The exported motion changes only floats 6–11 in each record. The
  [camera in world space](sightfit.md) and rotor data remain byte
  identical. The peak change of eye position in the cabin is 1.34 mm
  and peak relative rotation is 0.133°. No fit runs during flight.

### Why some drift remains

Subtract each station's median over the shot. During the first second,
the median shift across the middle third of the sampled joint was
−4.92 px, with positive offsets pointing toward the mat. Let g be
the mean six-component derivative there. For each visible landmark
family form the mean outer product of its projection gradients. Let H be
the average of these matrices. For a required shift d, the smallest
first-order RMS displacement of those other projections is

    min sqrt(xᵀ H x) subject to gᵀ x = d
    = |d| / sqrt(gᵀ H⁻¹ g)

The median minimum for those 30 exposures was 0.41 px using three
groups, the fasteners and rail, both arch edges and the compass case.
Including the engine cover and blade centres raised it to 1.90 px.
This measures displacement of existing projections. It cannot assign
the original discrepancy uniquely to the camera, shape or stabilization.
The retained fit reduces this initial joint drift to −4.49 px and the
late one near frame 840 from −3.63 to −3.00 px. Opposite errors on the
two ends of the joint during the bank remain visible.

## Checks

Rotate through three groups of whole seconds. Withhold each group
from both the pose and feature refinements and pool the predictions.
The seed track, geometry and reference patches come from this same
recording. This tests interpolation of the incremental change within
one flight. Values are median / 90th percentile errors in native pixels,
along the projected normal on curves and Euclidean at corners.

| Feature | Samples | Earlier | Refined |
| --- | ---: | ---: | ---: |
| Receiver | 1,358 | 2.09 / 5.93 | 1.76 / 5.64 |
| Power lead | 581 | 1.43 / 5.84 | 1.19 / 4.97 |
| Deck studs | 910 | 2.37 / 5.09 | 2.01 / 4.56 |
| Joint | 40,170 | 0.78 / 2.55 | 0.62 / 2.23 |
| Seal | 81,197 | 0.33 / 1.72 | 0.33 / 1.54 |
| Flange | 73,495 | 0.34 / 1.65 | 0.34 / 1.47 |
| Side return | 34,267 | 0.79 / 3.28 | 0.77 / 3.22 |
| Compass case | 5,760 | 1.36 / 4.20 | 1.47 / 4.22 |
| Third fastener, withheld throughout | 529 | 0.45 / 0.86 | 0.49 / 0.94 |
| Engine cover | 42,449 | 1.05 / 4.22 | 1.18 / 4.07 |
| Blade centre | 32,706 | 0.65 / 2.29 | 0.69 / 2.27 |

In the final all-frame solution, the independent 720-line third
fastener check at 1080p scale changes from 0.48 / 0.91 to 0.50 / 0.94
px. The four strongest [latch](latch.md) corners, excluded from fitting,
change from 0.60 / 1.49 to 0.64 / 1.51 px across 164 measurements.
For that check, estimate each corner's position on two groups of seconds
and hold out the other one in turn.

A centred difference check of each of the six pose and three landmark
derivatives gave errors below 4e−8 with scan offsets fixed. In the actual
correction, the largest difference between the linearized prediction
and a fresh projection including scan motion was 0.031 px.

## What changed in the game

Render the same `1b8c50c` build and change only the track. Use native
1920 × 1080 F4 at 30 Hz, with eleven [short exports](sightscore.py),
discarding six frames of pre-roll after the first segment. Compare each
of the 930 frames with FFmpeg's BGR decode of the pilot video, matching
[compare.py](compare.py). The [geometry labels](gaps.md) come from the
original track for both films. Temporal MAE measures the error in
consecutive Y′ differences. Both errors are in 8-bit codes.

| Region | RGB MAE | Temporal MAE |
| --- | ---: | ---: |
| Windshield joint | 31.806 → 30.715 | 24.464 → 24.348 |
| Seal | 11.276 → 11.132 | 5.310 → 5.220 |
| Panel lip | 25.114 → 24.849 | 20.636 → 20.913 |
| Engine cover | 9.555 → 9.608 | 6.217 → 6.250 |
| Compass | 14.945 → 15.015 | 9.090 → 9.122 |
| All cabin labels | 10.749 → 10.718 | 5.108 → 5.099 |
| Blade and sweep | 7.379 → 7.363 | 6.094 → 6.086 |
| Outside | 6.941 → 6.942 | 2.655 → 2.657 |
| All pixels outside publisher graphics | 8.707 → 8.693 | 3.875 → 3.872 |

RGB PSNR rose from 25.135 to 25.171 dB. The effect is small. RGB MAE
fell on 640 frames and rose over much of 15–24 s. In the [pilot's bank](https://youtu.be/SvJ_o_QdmI0?t=119)
the dark seal tracks closer to the bright edge. In the [late glance](https://youtu.be/SvJ_o_QdmI0?t=145)
the joint still sits too low and the felt lacks the bright fine texture
of the recording. The pose fit does little for the appearance of the
compass face.

For historical context, compare the 13 and 24 s frames with the two
earlier single PNG captures. Pooled RGB MAE was 9.573 on `56196c0`
and 9.575 on `118a3ce`. The two frame pairs from the new film test
gave 8.017 and 7.996. These older stills lack motion history and video
compression and include many other differences in the scene. The
[earlier still comparison](gaps.md) used OpenCV VideoCapture to decode
the reference. Its RGB values differ from FFmpeg’s by a mean 1.51 and
1.75 codes at these two times.

The [runway and skyline check](sightscore.py) found the same 4.595
luma MAE on 31.3 million runway samples in both exports. Across 12,307
shared skyline samples the p90 error was 5.778 → 5.645 px. Across 1,938
centreline samples it was 6.22 → 6.05 px. The p90 change in signed
skyline error over 13 frames rose from 1.47 to 1.58 px. Even with
identical world projections the cabin boundary, lighting and compressed
pixels can differ.

On a shared Radeon 780M the median of the eleven segment GPU medians
including capture was 11.64 → 11.54 ms. The runtime code is identical
in these two runs. Timing variation here gives no evidence of a speedup.

## Playback and handover

The two tracks share the same 59,520 byte format. At 240 Hz, all 7,440
ticks passed the [motion checks](motion.cpp). The first sustained
wheel load moved one tick earlier to 26.7958 s and the second stayed at
28.1750 s. Peak bank changed from 11.706° to 11.703°, acceleration from
3.606 to 3.608 m/s², angular acceleration from 65.101 to 64.123°/s²
and inter-key jerk from 11.341 to 11.344 m/s³. The [gear checks](gear.md)
gave 1.28 → 1.29 mm and 0.086° at p95 for loaded starts versus the next
exposure. The [seat checks](seat.md) covered 14,871 transitions and gave
108.9 mm cabin clearance for both tracks. The [deck checks](deck.md)
retained coverage on all 2,193 lower cabin and 957 roof rays, including
the off-axis tests.

## Reproduce the fit

Use the silent 1920 × 1080 30 Hz source in BT.709 limited-range 4:2:0,
the [usual scientific Python environment](README.md#camera-motion-within-the-cabin)
and FFmpeg. Use the same input motion and stations after updating the
installed track. The cache is local measurement data.

```sh
D=.cache/eye
mkdir -p "$D"
git show edc80d6:assets/kerrville.track > "$D/start.track"
git show edc80d6:engine/traveler_sections.inc > "$D/sections.inc"
export PYTHONPATH=. OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1
python3 research/traveler/eye_solve.py survey "$SOURCE" "$D/start.track" "$D/eye.npz" \
    --sections "$D/sections.inc"
python3 research/traveler/eye_solve.py solve "$D/eye.npz"
python3 research/traveler/eye_solve.py solve "$D/eye.npz" --export "$D/eye.track"
```

The [wider search](eye_parallax.md) tests the residual sideways drift
of the receiver and its fasteners during the turn.
