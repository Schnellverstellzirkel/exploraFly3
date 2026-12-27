# Measuring readout with a moving propeller

The [landing](https://youtu.be/SvJ_o_QdmI0?t=118) gives two complementary
observations of the optical system. The rigidity of the canopy constrains the
[camera path](rig.md). A propeller sweeps enough angle during one scan that
its observed curvature constrains *when* the same rays hit the sensor.

## Reproduce the fit

After the rig solve, keep the same local source directory and staged files.
Keep the original phase prior fixed when comparing models.

```sh
git show 344bc47:assets/kerrville.track > /tmp/rig/prior.track
python3 research/traveler/fit_rotor.py .cache/traveler /tmp/rig /tmp/rig/prior.track --check
python3 research/traveler/fit_rotor.py .cache/traveler /tmp/rig /tmp/rig/prior.track
```

The second run writes `rotor.track` and `traveler_axis.inc` in the staging
directory. Install them together as `assets/kerrville.track` and
`shaders/traveler_axis.inc`. The body, audio and shutter all use that
shaft. The blade centreline shares the same calibration.
The original four rotor channels initialize each solve. Only three of them
change. The world and camera motion come from the staged rig.

## Sensor and motion

[Kannala and Brandt](https://users.aalto.fi/~kannalj1/calibration/Kannala_Brandt_calibration.pdf)
describe projection models for wide lenses.
[Rolling Shutter Camera Self-Calibration](https://arxiv.org/abs/2608.01509)
considers intrinsics and scan motion jointly. We can simplify this problem
using the known rotation axis of a roughly rigid two-blade assembly.
For a rectilinear ray with slopes **t**, use the scan coordinate
**t** / sqrt(1 + 2 |**t**|² / 3). The coefficient follows by matching
atan(r)/r at the optical axis. This costs a single reciprocal square root.
It avoids extrapolating a polynomial that folds over at wide fields of view.

Measure subpixel crossings at three fractions of the local silhouette
contrast, sampling perpendicular to the predicted apparent blade at 36
radii. Downweight slopes, implausible chord lengths and low contrast.
A first solve locates candidate tips. Radial contact and normal displacement
then constrain the centre, axis and swept centreline alongside a banded
trajectory of phase and scan vectors. Eliminate the time series once per
iteration. No optimization or reference imagery is needed at runtime.

| Centre residual in delivered pixels | Median | p90 | p99 |
| --- | ---: | ---: | ---: |
| Initial registration | 3.608 | 9.309 | 16.508 |
| Linear scan with fresh fit, excluded frames | 1.368 | 4.872 | 13.961 |
| Curved scan with fresh fit, excluded frames | 1.148 | 3.627 | 8.208 |
| Curved scan using all observations | 0.609 | 2.058 | 5.807 |

The middle two rows rotate which one in eight frames contributes no
corrections or tips, then pool 32,446 high-contrast strips. The prior and
camera were measured from the same recording. This tests interpolated
corrections **within this flight**. It cannot certify a camera make or a
different flight. With all observations, the median radial residual of 1,025
tips changes from 9.03 to 3.53 mm in the assumed geometry.

The rotor speed is ambiguous by half-turns at 30 Hz. The retained speed
prior selects one extra full turn per frame. The scan direction that follows
from this choice is predominantly horizontal, decreasing toward the right.
The median time gradients are −12.83 and +0.07 ms per focal length. The calibration uses the original
−12.81 ms horizontal term as its fixed prior. These
are effective quantities after stabilization. A stationary subject and a
rotating blade can show different residual motion.

## Exposure

The [AA-5 type certificate](https://www.macmak.com/flying/AA5B/Type_Cert_A16EA_Rev_16.pdf#page=1)
includes fixed-pitch 73-inch propellers. Use the 59-inch option for a
geometric estimate. The exact installation in the video is unknown.
Widths across the apparent blade drop from 115 to 71 mm between radii
0.30 and 0.86 m. Project the axial extent of a pitched section onto
the disk along the actual sightline. Integrate the resulting interval
over a finite shutter and a box pixel using the same analytic primitive as
the Wyvern. The sun sees the equivalent projected chord at the time the
receiver was photographed, with a different angular footprint.
