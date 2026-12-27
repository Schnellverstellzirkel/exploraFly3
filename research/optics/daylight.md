# Looking out of shade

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
