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

## Measuring changes in integration time

With a fixed 310 µs shutter the recorded approach and its render agree
about the blade centre but disagree about the width of the moving edge.
Compare the 320 × 208 crops starting at (693,338) in frame 38 and
(936,365) in frame 844. Inspect adjacent frames at 30 Hz. In the first
crop the pilot sees a pale, spread tip over the bright horizon.
On rollout the shadow is appreciably denser. The normal gradient across
the moving blade measures distance per pixel, accounting for the bent
readout. Convert twice the 25–75% crossing separation to an effective
travel. Subtract the control's travel on each bearing, divide by the
local tangential velocity and add the known 310 µs. This differential
test reduces the bias due to optical softness. It remains sensitive to
tone mapping, the shaft speed assumption and changing background.

Use a 930-frame F4 export at 1080p30. Freeze the [geometric labels](gaps.md),
shaft probe and 310 µs control from `8f30ae4`. Save the meter readings
from the adaptive renderer at the same resolution. The optional switch
reports data **after** the ordinary timing measurements.

```sh
make -f Makefile -f research/traveler/lab.mk build/traveler-timing
build/traveler-timing 1920 0 930 1 --meter > build/exposure.txt
PYTHONPATH=. python3 research/traveler/blade_meter.py pilot.mp4 classes.bin \
    build/exposure.txt control.mp4 adaptive.mp4 --probe build/control-receivers
```

At 19,937 valid crossings between radii .415 and .835 m the per-second
median estimate decreases from 399 to 242 µs. On the middle second of
each group of three, the correlation between those estimates and the
mean metered durations is .940. The fixed shutter has 33.92 µs mean
absolute error, the adaptive controller 17.82 µs. Median signed blade
centre errors on those frames are +.032 and +.040 px. Across the first
three seconds the median rise-width error goes from −10.40 to +1.40 mm.
In the last second it goes from +6.71 to +1.77 mm.

[Video autoexposure](https://datasheets.raspberrypi.org/camera/raspberry-pi-camera-guide.pdf#page=41)
can trade shutter time against gain at a given total exposure. Here the
photographic meter blends 60% reflected light and 40% incident light
in stops. Remove compensation, recover the reflected estimate from the
last measured gain and limit the integration change to one stop either
side of 310 µs. Optical gain still follows the original controller.
Across the landing the shutter spans 245–414 µs. The same duration
drives motion exposure, the blade, its reflections, moving shadows and
lamp integration. The phase, scan timing and simulation clock stay
independent. The inferred response is a model of this recording. The
sensor's actual exposure program is unknown.

Test the shutter alone after the [paint](enamel.md) and [foot](foot.md)
updates. In the fixed blade and sweep regions, held RGB MAE changes
from 6.907 to 6.764 and temporal Y′ from 5.781 to 5.597. Over the whole
movie they change from 7.142 to 7.137 and 3.611 to 3.600. Scaling the
time directly with gain, equivalent to nearly constant ISO, also helps
but leaves held blade error at 6.808 and 5.656. The reflected estimate
still gives too much tip contrast during approach.

A 925-frame stress run at 1280 × 720 included startup, F4 toggles,
stationary views, a real takeover and 150 live samples, ±3 EV steps,
views pitched −70° and +68°, and wraparound. After each cut or return
from vision the first shutter was 310 µs. The four steady viewing
directions recovered their previous gains to .02 or better after each
compensation sweep. A sudden compensation change can affect shutter
time for one frame. It remained inside 155–620 µs. The clean view
stayed at 12.5 ms, with identical PNGs on all four displaced-eye deck
checks. Average frame medians in the [interleaved timing test](enamel.md)
were 4.143 → 4.019 ms clean and 5.304 → 5.280 ms with glasses, within
the spread across runs.
