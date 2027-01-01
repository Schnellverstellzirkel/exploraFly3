# Looking out of shade

This is the initial global model. [Reading a dial against daylight](glance.md)
updates the angular weighting, local response, focus and blade integration.

The direct view and the recording now answer different questions. F4 retains
the camera exposure, in particular the calibrated key in the airfield flight.
An observer looking outside should still read the panel in shade. Turning down
to the panel should leave the world through the canopy recognisable.

## Evidence and limits

A light entering the pupil is not a camera setting. The problem on a conventional
display is to preserve useful contrasts over a much smaller range.
[Krawczyk et al.](https://resources.mpi-inf.mpg.de/hdr/lightness/krawczyk05eg.pdf)
use illumination frameworks to explain lightness.
[Irawan, Ferwerda and Marschner](https://www.cis.rit.edu/people/faculty/ferwerda/publications/EGSR05-hdr.pdf)
model the dynamics of visibility in image sequences.
[Photopic threshold experiments](https://pubmed.ncbi.nlm.nih.gov/9291617/)
and [perceived contrast measurements](https://pmc.ncbi.nlm.nih.gov/articles/PMC3039668/)
both show fast recovery in daylight. Durations differ by task, visibility and
direction. A decrease within the photopic regime can recover particularly
quickly. That result cannot be extended to dark adaptation at night.

The engine has the sky irradiance and radiance at the eye. It lacks gaze data,
the player's room luminance and a calibrated display. Use those first two
signals and choose the following approximations for **daylight**. All numerical
parameters below are design choices. No observer study has validated the result.

## Model

* The existing 2,048 stratified rays still write the same linearly split
  quarter-stop histogram. Combine their two classes. Whether a surface belongs
  to the aircraft has no bearing on the adaptation weight of its pixels.
* For luminance ratio `r` to a diffuse card in the prevailing illumination,
  accumulate `q = mean(sqrt(5r/(4+r)))`. This equals one on the card. The
  bound at high luminance limits a glint's influence and the square root
  includes information from shade. The 64 coefficients are prepared once.
  Map `s = 1.75 log2(q)` to `s / sqrt(1+(s/2.5)^2)` stops relative to incident.
  This derivative is continuous and never exceeds one. A dark surface gives
  partial evidence of dimmer illumination. A change to the actual sky moves
  the incident reference itself.
* Advance two independent adaptation levels in stops. The fast component
  uses 45 ms toward dimmer fields, 80 ms toward brighter. A 500 ms component
  supplies 20% of the response. Each is integrated exactly for held input.
  A rapid turn can lose all corresponding image samples while keeping both
  states. A seek, scene restart or switch of observer invalidates them.
  The two-slot queue still delays readings. Advancing a held measurement
  another frame in a trace experiment reduced mean disagreement between the
  24 and 60 Hz runs slightly but increased the largest panel step from
  0.246 to 0.301 EV. Keep the smaller step and avoid prediction.
* For exposed luminance `y`, the target display luminance is
  `y(y² + .178 y + .00596)/(y³ + .193 y² + .333 y + .00232)`.
  Fit a low-order rational to the desired shadow, middle and shoulder
  response. Anchors include .003 → .0055, .2 → .18, 1 → .78, 2 → .90.
  Black stays black. Subtracting numerator from denominator gives positive
  headroom, and all coefficients of the derivative's numerator are positive.
  The chroma limiter uses the fourth norm of this headroom and the brightest
  primary's excursion. It preserves hue toward highlights.
  Point evaluation avoids an extra image pyramid, halos and history buffers.
  This is simultaneous tonal compression with global adaptation. It cannot
  reproduce local retinal sensitivity or gaze-driven changes.

The additional state is on the CPU. The normal view uses the existing display
pass, including through depth of field. Negative compression in **internal
shader uniforms** selects the visual response. Stored gain, shutter and
compression remain in the original trace format. Replaying a measured
automatic normal view keeps the visual response. Manual brackets keep the
photographic curve.

## Flight test

```sh
make -f Makefile -f research/optics/quality.mk build/sight build/optics
build/optics
tools/validate build/sight /tmp/look-24 24 960
tools/validate build/sight /tmp/look-60 60 768
```

Append `eye`, `f4` or `all` for every frame of the chosen sequence.
The fixtures hold the airframe still, move the eye to the instruments, return
to a snowy horizon and rotate from an open valley into shade and back. The
linear percentiles sample each class before optics. In the level cockpit
34.1% of pixels are on the aircraft with a median luminance of 0.000455.
The exterior median is 0.022516, nearly 50 times higher.

Measurements on Radeon 780M using Vulkan validation. Swing is the absolute
gain change in stops from t=0 to the sample nearest 1.91 s. Peak step is the
largest absolute difference between consecutive samples in the direct view.

| Path | Hz | Old swing | New swing | Old peak step | New peak step |
|---|---:|---:|---:|---:|---:|
| Instruments | 24 | 2.052 | 0.895 | .417 | .246 |
| Instruments | 60 | 2.011 | 0.897 | .167 | .101 |
| Forest | 24 | 1.410 | 0.931 | 2.906 | .204 |
| Forest | 60 | 1.417 | 0.936 | .067 | .082 |

At 60 Hz the forest step is a little larger with faster settling. At 24 Hz
the previous jump occurred when the 162° scan exceeded the temporal
correspondence limit in one frame. At 2.66 s the valley was still 0.70
stops below its later level. The new result is 0.07 stops above it.
Histogram-driven F4 readings matched across both builds at 24 Hz. Pixel
comparisons need a repeatability check. Even two runs of the same executable
showed a few half-float differences on the lit cowling which predictive
coding can propagate.

Terrain adapted from [© Kartverket](https://www.kartverket.no/) under
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

## Field focus in the unaided view

The angular field displayed by a monitor stays fixed as the virtual camera
zooms. A changing focal length should not grow a 55 mm pupil. For the
unaided view take a nominal 45° vertical display, infer a field luminance
from the adapted gain and use the binocular
[Stanley–Davies formula](https://pubmed.ncbi.nlm.nih.gov/8594531/)
used in [Watson and Yellott](https://doi.org/10.1167/12.10.12).
For luminance L in cd/m² and circular field area A in square degrees,

    D = 2 + 11.5 / (2 + (LA/846)^0.41) mm
    R = height * (D/2000) * abs(1/z - 1/focus) / (2 tan(22.5°)) pixels

The 45° disk extrapolates the original fit and is a display assumption.
At 1473 cd/m² this gives 2.414 mm against a mean of 2.39 mm in
[87 outdoor observers](https://pubmed.ncbi.nlm.nih.gov/30045115/).
That is one population check. It cannot predict an individual response.
Adapted mean grey already includes the two brightness time constants.
Use the estimate for blur only, with no second exposure multiplier.
Accommodation still uses a robust centre-weighted depth and a deadband.
No gaze tracker, direct pupil measurements, age correction or independent
reflex delay are assumed. In recorded flights locking exposure now leaves
accommodation active. F4 retains its calibrated glasses lens.

The downy birch at 1920 × 1179 dropped from 6.58 to 1.73 px per diopter
on the same pose. The 1 m target in `build/optics_gpu` has the same focus
and radius with automatic and recorded gain. Repeating the 24 Hz, 960 × 540
F4 sight test on AMD produced a maximum difference of eight codes and
mean absolute peak-channel difference of 0.0065 over 24 images, including
the predictive codec. The optical change versus a matched control was
0.0058–0.0084 on this measure. This test does not establish bitwise pixel
repeatability.
