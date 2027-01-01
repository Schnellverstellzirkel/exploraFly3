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

## Projected blade sections

The [AA-5 installation list](https://gpa.grumman-parts.com/wp-content/uploads/2014/04/A16EA.pdf#page=1)
permits both 7359 and 7357 variants of the McCauley 1C172, each in BTM
and SBTM forms with different spacers. The allowable diameters are
71.5–73 inches. Use a 73 × 59 model to match the shaft calibration.
This choice also sets the comparison range for the [static run](loading.md).
The 57-inch alternative has a lower maximum static speed of 2348 rpm.
The movie does not identify a part number or its repair history.

[McCauley 730720 rev 6](https://www.scribd.com/document/672236529/730720-fixed-pitch-propeller-rev-6)
tables 4-29 and 4-30 give new widths and twist. Fit six blade stations
between 15 and 36 inches. Use midpoint widths and interpolate the 59-inch
angles β between the adjacent pitch series. A two-parameter approximation
for tan β is .3102 / (r + .216) in metres. Maximum angular residual is
.11°. Hold the slope constant inboard of 12 inches. Assume the section
chord projects at cos β along the shaft. With u = max(0, r − .457) /
(.9271 − .457), the nominal projected width 124.8 − 55.7 u² mm fits all
six stations to .8 mm. End the last half-inch with an elliptical tip.
The inner shank and cap shapes are approximations. The [repair
limits](https://www.aviationpros.com/aircraft-maintenance-technology/engines-parts/aircraft-engines/turbine-engine-maintenance/article/10377563/how-much-is-too-much)
in table 4-32 bound plausible reductions at the common stations.
The MTM and TM series use separate limits.

To measure the apparent widths independently of the exposure solve,
render a nominal 930-frame F4 movie from the revised geometry with only
`wideChord` and `taper` set to .1248 and .0557 in `traveler_shaft.inc`.
Keep the earlier flat-colour blade for the control (`e24621b`). Keep the
labels from `8f30ae4` and meter log from the adaptive shutter test. Use
the updated probe to supply shaft coordinates. The script also runs the
independent dimensional load calculation on the current checkout.

```sh
make -f Makefile -f research/traveler/lab.mk build/survey-receivers
PYTHONPATH=. python3 research/traveler/planform.py --survey \
    pilot.mp4 nominal.mp4 classes.bin build/exposure.txt
```

Compare matched crossings from .32 to .878 m where travel is below 80%
of projected width. Each end of a strip must have standard deviation under
7 codes and the two means must agree within 12. Divide the width residual
by 1 − tan β (ray · tangent) / (ray · axis) to undo projection. Fit the
remaining width and taper with a soft L1 loss at 3 mm. The split holds out
every middle second of three. An initial trial with diffuse return from
the white nose yielded 122.97 and 57.61 mm on 13,854 strips. The adopted
values are 123 and 57.6 mm. The 6,647 held strips give 122.49 and 57.32.
With the earlier blade lighting the control gives 122.77 and 58.14 mm
on 13,764 fit strips, 122.30 and 57.91 on 6,584 held. Tenths of a
millimetre here depend on photometry and selection. These estimates
are for the simulation only.

## Returned light at the rear face

The [manufacturer's owner manual](https://mccauley.txtav.com/-/media/mccauley/files/manuals/mpc26.ashx#page=90)
specifies a matte black rear face on a typical single-engine tractor.
The bright tip colours face forward. To the pilot the inboard part gets
more returned light from the white nose than the outer part. Use the same
pitched normal and illumination when the blade appears in the clearcoat.
Two diffuse hemispheres supply ground and sky. Their effective strengths
and colours are estimated in the model's lighting units.

Approximate the nose bowl by a coaxial disk of radius s = .32 m, about
the projected area of a .45 × .23 m semi-axis ellipse, h = .26 m behind
the blade. The [area-element to disk view factor](https://ntrs.nasa.gov/api/citations/19690007459/downloads/19690007459.pdf#page=176)
for a parallel patch is (1 − a / sqrt(a² + 4 h² s²)) / 2 where
a = r² + h² − s². The tangential contribution of the pitched normal
cancels by symmetry. The remaining factor is cos β times the parallel
result. Here h exceeds s tan β even at the root, so no part of the disk
is behind the receiving plane. Mix in the bowl return by this fraction,
with its frontal flux set by the sun's axial component. Under rear
illumination the same disk shadows direct sunlight on the blade. A
35 mm smooth boundary allows for the simplified nose outline.

## Matched moving checks

Use the [fixed blade and sweep regions](gaps.md), including their edges.
Each pair is RGB MAE and temporal Y′ MAE on the same recorded motion.
The shutter and sensor response stay fixed across the three variants.

| Portion | Before sections | Sections alone | Sections and light |
| --- | ---: | ---: | ---: |
| 0–6 s | 7.734 / 5.806 | 7.697 / 5.843 | 7.440 / 6.201 |
| 6–13 s | 6.308 / 4.557 | 6.303 / 4.553 | 6.287 / 4.687 |
| 13–19 s | 6.357 / 5.150 | 6.324 / 5.097 | 6.133 / 4.975 |
| 19–25 s | 6.497 / 5.762 | 6.376 / 5.528 | 5.889 / 4.885 |
| 25–31 s | 6.875 / 6.996 | 6.786 / 6.839 | 6.196 / 6.019 |
| Held seconds | 6.764 / 5.597 | 6.710 / 5.509 | 6.446 / 5.299 |
| All blade | 6.728 / 5.594 | 6.673 / 5.515 | 6.379 / 5.312 |
| Entire frame | 7.137 / 3.600 | 7.134 / 3.594 | 7.125 / 3.580 |

Early temporal contrast remains excessive near the tip. Using the fixed
[paint bearings](enamel.md) and old probe, adding the lighting changes
held pulse MAE from 3.010 to 3.019 on 382,000 observations. At the 4,424
direct and reflected overlaps it worsens from 8.968 to 9.428.

Check both modes of the [displaced-eye turns](cowl.md). For a rear-light
stress test change the two mode-3 yaws in `deck.cpp` to −125° and +158°,
aim the tip views at (−28, 8), and keep their zoom. Compared with removing
only the direct term, the 99th percentile of signed Y′ change is +15.6 and
+21.3 in these views. The matte blades remain dark against lit grass.
Interleaved 1080p runs from frame 410 on Radeon 780M gave mean frame
medians of 3.888 → 4.012 ms clean and 4.913 → 4.961 ms wearable for
adding rear illumination. The cabin pass alone took .385 → .395 ms
clean and .362 → .369 ms wearable.
