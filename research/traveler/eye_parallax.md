# Why the receiver drifts sideways

At [121 s in the pilot video](https://youtu.be/SvJ_o_QdmI0?t=121)
two small fasteners remain visible at the lower edge. The upper frame
moves to the right as the aircraft banks. The outward fastener on the
deck projects much too far right in the [first refinement](eye_pose.md).
Its displacement exceeds the 14 px radius used to find the point.

[Search again](eye_parallax.py) with a 42 px radius and the same
33 × 33 luma patches and correlation threshold. This gives 16,960
stationary observations, including 207 on the deck during seconds
2 through 6. The lower features are the fasteners, receiver, antenna
and cable. The upper features include the visor rail, screws, wire and
compass case. Retain both image coordinates for each patch.

As a check, hold the camera from `db81fda` fixed, and refit the three
coordinates of each fastener over the whole sequence by robust
triangulation. In second 3, observed minus predicted is still
**−23.7, −2.2 px** on the outer fastener and **−10.7, −3.3 px** on
the inner one. The two median horizontal speeds are +1.6 and +0.5
px per frame respectively. The [measured scan](rotor.md) at the outer
fastener is only about one eighth of a frame. Even attributing all
its movement during readout to an error cannot explain the miss.

## Comparing physical explanations

Start from the same `edc80d6` trajectory for each test. Linearize
bearing and inverse depth separately at each landmark. As in the
[first study](eye_pose.md), a common recalibration also changes the
nominal bearing at the reference eye. Use a robust loss, then check
the **horizontal** residuals of the lower points in pixels. Rotate
three folds of whole seconds, and separately withhold the entire
five-second turn. The last column covers both coordinates on upper
hardware for the three rotating folds.

| Extra fit | Lower all | Lower in turn | Whole turn withheld | Upper all |
| --- | ---: | ---: | ---: | ---: |
| Fixed camera | 2.16 | 11.01 | 11.28 | 0.59 |
| Readout direction and time | 2.13 | 11.04 | 11.30 | 0.59 |
| Independent focal lengths | 2.18 | 11.29 | 11.48 | 0.60 |
| Focal lengths, centre and skew | 1.85 | 9.46 | 9.85 | 0.71 |
| Also radial, tangential and thin prism | 1.68 | 8.25 | 9.03 | 0.68 |
| Deck compliance | 2.22 | 9.27 | 9.36 | 0.59 |
| More flexible deck | 2.35 | 9.25 | 9.52 | 0.59 |
| Crop centre and scale | 1.64 | 8.56 | 8.06 | 0.74 |
| Rotation | 1.27 | 3.68 | 5.59 | 0.75 |
| Translation | 1.86 | 10.00 | 9.75 | 0.69 |
| Rigid pose | 1.07 | 1.74 | 3.90 | 0.55 |

* [Project Aria's lens models](https://facebookresearch.github.io/projectaria_tools/gen2/technical-specs/device/calibration_insights/camera_intrinsics_models)
  show how asymmetric projection terms arise in wearable cameras.
  Here the corrections act on a delivered, already rectified image.
  On 1,873 [external tracks](sightlines.py) with at least twelve
  observations, the median / p90 epipolar discrepancy on one long pair
  per track was 1.107 / 4.164 px. Applying the cabin's median extended
  lens parameters worsened that to 1.220 / 4.421 px. This is a
  conditional check at the existing world poses. The test gives no
  reason to change the lens.
* Allow the whole deck to rotate and translate linearly with specific
  force estimated from the [aircraft motion](sightfit.py). Try prior
  widths of 5 and 120 mm or mrad per g. This can only test slow,
  load-dependent motion. It gives little support for loosening the
  receiver relative to the frame.
* [Gyro-based stabilization](https://www-graphics.stanford.edu/papers/stabilization/)
  can resemble a changed camera rotation. [Yu et al.](https://openaccess.thecvf.com/content/WACV2025/papers/Yu_SensorFlow_Sensor_and_Image_Fused_Video_Stabilization_WACV_2025_paper.pdf)
  also discuss image and sensor contributions. Test the six recorded
  head coordinates as predictors of reframing, rotation, translation or
  both components of pose. Fit one constant matrix for the shot. These
  regressions diagnose dependence on the head movement. The full model
  has more parameters and no inertial ground truth, so the results do
  not identify the camera's stabilization method.

The lower points have much poorer coverage during the bank than during
the flare. The wide search can also admit false matches near clipping,
especially on the compass. The initial track and feature selection used
the same recording. The results test the incremental models within
one flight.

## Reproduce

After [measuring the initial patches](eye_pose.md#reproduce-the-fit),
use the same source, cache directory and Python environment. The
optional [ground observations](sightfit.md) keep their original native
coordinates. Omit `--movie` to reuse a previous wide survey.

```sh
python3 research/traveler/eye_parallax.py "$D/eye.npz" "$D/wide.npz" \
    --movie "$SOURCE" --world "$GROUND/observations.npy"
```

The [joint eye and rotor test](eye_joint.md) checks a physical update
against these observations, the runway and the aircraft motion.
