# Full-field recording through a head turn

At 1920 × 1080 the old F4 mapping sent the midpoint of each side
52.8 pixels in from the actual edge. Its centre magnification was 1/0.90.
The lens also predicted motion in a different coordinate system from
the one used to encode the image. Both effects came after the pilot,
zoom and projection had already chosen a ray. F4 now retains that ray,
including the full 124° wide stop and the principal point. The
[measured 63° horizontal crop](../video/glasses.md) is a calibration
fixture. The wider field in play is intentional.

## Which motion survives stabilization?

[Ray-Ban](https://www.ray-ban.com/usa/l/discover-ray-ban-meta-ai-glasses)
lists adjustable stabilization on 1080p+ 30 Hz recordings. The
[Grumman flight](https://www.youtube.com/watch?v=SvJ_o_QdmI0) does
not identify a setting or provide inertial data. In native 1080p crops,
the ridge stays coherent through the pan at 170.4–171.2 s, while the
pilot's panel check at 59.26–60.06 s shows appreciable directional
softening. The propeller at 131 s sweeps a curved path over the runway.
A fast moving object can retain the sensor's readout even when the
distant scene has very little residual skew.

[Karpenko et al.](https://www-graphics.stanford.edu/papers/stabilization/)
use gyroscope rotation for stabilization and rolling shutter correction.
[Zhang et al., 2026](https://arxiv.org/abs/2608.01509) constrain points
at both row and reference times. Here we have both rigid transforms in
the engine. We can separate the angular component at infinity from
body motion and translation without estimating flow during play.

[readout_reference.py](readout_reference.py) measures adjacent-frame
Lucas–Kanade flow on the local flight video. A robust fit separates
rotation and ground-plane translation using the existing horizon guides.
Apply each hypothesis at both ends of the [93 longer intervals](../video/glasses.md)
in the 39.6–48.4, 65.8–71.47 and 75.2–85.4 s windows. Fit the pose on
two thirds of the SIFT matches in horizontal order and score the other
1,899 points. The table gives median / p90 residuals on the rectified
720p grid at f = 1,050 px. The 1080p repeat measures the velocities
again and retains the same long-interval correspondences.

| Mapping and readout | 720p flow | 1080p flow |
|---|---:|---:|
| Previous F4 warp and scan | 1.183 / 3.990 | 1.181 / 3.991 |
| Full field, uncompensated scan | 0.750 / 2.006 | 0.749 / 1.999 |
| Full field, centre time everywhere | 0.716 / 1.856 | 0.716 / 1.856 |
| Full field, angular correction | 0.717 / 1.858 | 0.716 / 1.859 |

The last two fits are essentially tied. Ground features give weak
evidence for the remaining translation term. We retain it because near
objects have parallax and the [rotor measurement](../traveler/rotor.md)
supports a physical scan. The fitted displacement is a first-order
approximation, using a common five-pixel soft bound at 1080p. The
intervals overlap, the video has edits, and the original matching gate
and intrinsics used the same recording.

## Three uses of a motion vector

Let p be the offset from image centre. The CPU extracts the previous
to current focal ratio r from the square root of the determinant of
the rotational homography. It removes zoom and subtracts the identity
once, giving a homogeneous change (a, b) in current pixel units and
axial scale. For a linearly changing homogeneous position, the offset
at fraction t toward the previous sample is (p + ta) / (1 + tb).
Its derivative at zero is h = a − pb.

* Prediction uses the complete displacement r h / (1 + b) + (r − 1) p.
* The shutter integrates the physical displacement h scaled by exposure
  over elapsed time. Digital reframing leaves the exposure sharp.
* Row timing uses h minus the derivative of the same world ray at infinity.
  The scan coordinate and −12.81 ms per focal length follow the rotor
  model. Existing analytic rotor and wire samples keep their own timing.
  The separately fitted Kerrville camera keeps its original calculation.

[Seiskari et al.](https://arxiv.org/abs/2403.13327) describe a screen-space
approximation to moving-camera image formation. We retain one signed
depth per pixel. The readout shift and shutter radius saturate smoothly
at five and four pixels at 1080 lines and scale down with delivery size.
This bounds errors at newly exposed edges. It cannot reconstruct hidden
layers. Thin members and large accelerations remain difficult. The
[forward splatting work of Liu et al.](https://research.nvidia.com/labs/rtr/publication/liu2025splatting/)
shows why differing subpixel motions can defeat backward mapping.
The game adds no texture, pass or extra history.

## In-game checks

The same commands ran on each revision with the stock pilot. Regenerate
the input trace for each build because the pilot dynamics changed.
Values are median / p90 delivered pixels from 1920 × 1080 captures.
The still compares matched features between F4 and the unaided view.
For each 18-frame 30 Hz clip, use the sampled camera and body poses to
project each observed ray to an epipolar line in the next frame.
Measure the smaller distance to the world and cabin lines. This is
a consistency check with unknown depth and object identity. It is
optimistic because it allows either layer and measures just the
perpendicular error. No pose is fitted to the game pictures.

| Route 1 | 56196c0 | 118a3ce | Camera change alone | Matches after |
|---|---:|---:|---:|---:|
| Still at 4 s | 50.288 / 54.812 | 50.744 / 54.973 | 0.268 / 1.079 | 1,254 |
| Port wing check | 1.528 / 5.019 | 1.493 / 5.048 | 0.188 / 0.979 | 10,436 |
| Instrument glance | 0.709 / 2.042 | 0.712 / 2.042 | 0.106 / 0.469 | 14,638 |
| Bank | 1.884 / 4.410 | 1.915 / 4.356 | 0.139 / 0.587 | 11,762 |

On RADV 780M the Kerrville still at 13 s and both 18-frame MP4s at
13 and 27 s matched 118a3ce byte for byte. Native 420 × 320 comparisons
against video at 131 and 145 s still show a sharper simulated skyline
and different fastener shading. This test preserves the measured approach.

The [GPU probe](readout.cpp) checks 184,320 samples, including camera
cuts, 4°, 63° and 124° horizontal fields, 30/60/240 Hz and four render
sizes through 3840 × 2160. The worst visible prediction error against
double-precision projection was 0.00045 px, rising to 0.0375 px offscreen.
At 310 µs the maximum spurious shutter radius in a digital zoom fell from
2.855 to 0.000002 px. At 150°/s the worst error against the instantaneous
yaw derivative at 1080 lines fell from 0.220 to 0.0098 px. The latter
includes error from the finite time step.

At 1080p on the shared 780M, 96 warm-up and 60 measured frames per run,
the mean resolve time was 2.295 ms on 56196c0, 2.359–2.402 ms across
three 118a3ce runs and 2.350 ms in both final camera runs. Corresponding
median full GPU times were 13.66, 13.99–14.11 and 13.89–13.95 ms.
An earlier trial before restoring Kerrville's evaluation order reached
2.61 ms for resolve with several unrelated stages slower as well.
These small samples under variable load do not establish a speedup.

## Reproduction

Use the local 720p reference and [airborne feature caches](../video/glasses.md#reproduction).
An optional argument to the reference script selects a second 30 Hz
copy of the same edit for the flow measurement.

```sh
export FLY_PILOT=default OPENBLAS_NUM_THREADS=1
python3 -B research/optics/readout_reference.py
make -j2 -f Makefile -f research/trace/lab.mk -f research/optics/readout.mk \
    -f research/engine/lab.mk build/fly build/pilot-glances build/readout \
    build/readout-pose build/flight-cameras
tools/validate build/readout
build/flight-cameras 1920 60 2 1
out=.cache/readout
mkdir -p "$out"
build/pilot-glances "$out/glance.eft"
build/readout-pose "$out/glance.eft" > "$out/poses"
set -- --single --route 1 --mount cockpit --size 1920x1080 --mute
build/fly "$@" --glasses --start 4 --capture "$out/lens.png"
build/fly "$@" --no-glasses --start 4 --capture "$out/river.png"
set -- "$@" --replay "$out/glance.eft" --fps 30 --seconds .6
build/fly "$@" --start .78 --film "$out/glance.mp4"
build/fly "$@" --start 3.12 --film "$out/panel.mp4"
build/fly "$@" --start 5.1 --film "$out/bank.mp4"
python3 -B research/optics/readout_flight.py "$out"
```
