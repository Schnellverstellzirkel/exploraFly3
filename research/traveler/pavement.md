# Reflection from aggregate and paint

## Broadening a forward-scattering material

The [2026 microflake preprint by Jonathan Dupuy](https://arxiv.org/abs/2609.20394)
derives a particularly useful unit-reflectance material. It becomes Lambertian
at normal incidence and concentrates at grazing incidence. It sums all
orders for a particular quadratic normal distribution. It has no width
control. [EON](https://jcgt.org/published/0014/01/06/) addresses a different
problem, rough surfaces that get brighter in backscatter. Our approach
observes a broad forward peak. The difference matters for sunlit pavement.
[Asphalt measurements by Puttonen et al.](https://ieeexplore.ieee.org/abstract/document/4804801)
also show that the angular response changes with the state of the surface.

Let both unit directions point away from the surface. Write L and V for
their positive elevations expressed as cosines to the normal, and φ for the
difference in azimuth measured from mirror alignment. Define

    a = L + V
    d = 1 + L V
    b = sqrt((1 − L²)(1 − V²))
    r = b / (d + a)

Then d² − b² = a². The microflake response times π becomes

    a / (d − b cos φ) = (1 − r²) / (1 + r² − 2r cos φ).

This is a Poisson kernel on the circle. Its mean is one and its nth
Fourier coefficient is r^|n|. Introducing an independent, symmetric
azimuthal deflection with the same family of distributions and first
moment q therefore just multiplies r by q. That gives the engine a
continuous control from fully diffused (q = 0) through the original
material in the q → 1 limit. It is an effective angular scattering law.
The broader laws need not be exact solutions of the original microscopic
random walk.

There is no need to evaluate angles, roots, Fourier sums, convolutions
or even a half-vector on the GPU. Substitute r, cancel the common factor,
and write the near-cancelling denominator in terms of a vector sum

    π f = ((1−q²)d + (1+q²)a) /
          ((1−q)²d + (1−q²)a + q |light + eye|²).

This is symmetric in the two rays. For any one pair of elevations the
azimuth integral of f is 2. Integrating 2 V dV over [0,1] gives one for
every incident elevation. This property also holds for a mixture of
materials and for q varying symmetrically with the two elevations.
An incidence-dependent amplitude multiplier would generally break it.
Real materials absorb light, so their albedo and illumination are applied
separately. The shader uses q below one, including for nearly tangent rays.

## Validation

```sh
make -f Makefile -f research/traveler/lab.mk build/survey-azimuth
tools/validate build/survey-azimuth
```

[azimuth.cpp](azimuth.cpp) compares 840 directions with direct numerical
integration of the original microflake kernel against 8,192 azimuthal
deflections in double precision. It integrates the GPU response under a
uniform white dome at six incidences, six widths and 96 × 1,024 directions
per pair. Every one of the 3,539,784 samples is evaluated in both directions.

| Maximum relative error | Radeon 780M | RTX 4060 Laptop |
| --- | ---: | ---: |
| Angular convolution | 2.03e−7 | 2.16e−7 |
| Unit energy under a uniform dome | 4.83e−8 | 4.59e−8 |
| Reversed rays | 0 | 0 |

These are numerical checks of [the lobe](../../shaders/azimuth.glsl).
They say nothing about the fit to real paint, brightness calibration of the
sky or the image processing in the recording.

## Separating binder, stone and wheel paths

Two materials overlap at a paint edge. Interpolating roughness before a
specular evaluation makes a third material there. Compute each response
on its own and combine radiance with [the integral of the stroke](markings.md).
Use different mechanisms for the mineral surface and the dielectric
interface of the paint. The second uses a correlated Smith-GGX term with
a separate transmitted component. [Marking measurements](https://research.tue.nl/files/303263070/josaa-40-3-590.pdf)
motivate keeping this response independent. This experiment observes
daylight. It does not characterize retroreflection under headlamps.

Use the survey to check where to expect wear. On the primary strip, group
returns by strip coordinate and normalize laser intensity by each swath's
median on unmarked pavement 6–14 metres away from the axis. Omit pulses
within 19 cm of the paint edges. Over stations 430–530 m the centre dash
returns about 4 times the reference intensity, against about 8–9 for
the outlying white blocks. The corresponding magnitude of the change on
bare aggregate is much smaller. Infrared return strength is evidence
about the pattern of wear, not a visible albedo. [Research on operational
runway wear](https://research.usc.edu.au/esploro/outputs/journalArticle/Runway-Microtexture-Degradation-Under-Operational-Wear/991231317602621)
also motivates a separate longitudinal distribution of polishing.

For calibration, trace every fourth pixel in each axis of the 14 comparison
views into the surveyed runway. Classify them with signed distance to
the continuous paint strokes. Exclude the propeller, cockpit, publisher
graphics and a margin of 45 cm outside or 19 cm inside a paint edge from
the corresponding material sample. Invert the effective brightness response
using the incident flux, exposure, atmospheric depth, and observed change
across the windshield. Minimize robust residuals weighted by the local
camera response on the six calibration views. The two track profiles
describe combined nose and main gear traffic. They attach to the
runway and the displaced threshold at both ends. The coefficients include
the fixed illumination in the demonstration, so they are not absolute
reflectance measurements. The camera, aircraft and lighting never use a
reference frame at runtime.

Actual Vulkan renders sampled at the eight other views give the following
mean absolute errors per RGB channel in display codes. The last row
includes edges. These scores are for the smooth material model before
fine texture.

| Subset | Pixels | Previous | Separated materials |
| --- | ---: | ---: | ---: |
| Clear aggregate | 89,818 | 10.99 | 6.81 |
| Inside paint | 15,104 | 20.08 | 6.97 |
| Whole strip | 123,414 | 12.62 | 7.46 |

Two runs each, in reverse order the second time, on the 4060 Laptop
at 1920 × 1080 over all 930 poses in F4. The airport pass including
the lens and sky went from 0.368–0.372 ms to 0.295–0.296 ms.
The view as a whole ran at 698–700 GPU frames/s in the headless timing
harness. This excludes display, input and video encoding.

## Finite tracks and aggregate

Following the frequency separation in [sparse convolution noise](https://graphics.cs.kuleuven.be/publications/LLDD09PNSGC/),
use elongated kernels in runway coordinates for the tyres. A pass has
bounded length, width, offset and a small change of heading. The
cross-section uses interval coverage along the projected tyre normal,
with smooth compact support in the rolling direction. A deposited trace
can obscure paint, absorb diffuse light and polish the surface at the
same location. An independent stone field loses its fine variation as
the footprint grows. The filtering is approximate. No scanned tyre
image or repeated pavement tile is needed.

An experiment with a narrower polished centre and two darker edges
made every trace look freshly cut and too parallel. The 80th percentile
of 8-pixel lateral brightness changes in the wheel paths rose to 6.0
levels where the reference is 4.1. The single-pressure trace measured
3.8, up from 1.0 on smooth asphalt. Over 32 horizontal pixels the
result is still too quiet, 7.1 against 9.1. Checks used five views
from seconds 134, 137, 138, 142 and 148, within 85 m of the eye and 5 m
of the strip axis on unmarked pavement.

With the [plane-aware solar resolve](sun.md), the eight-view whole-strip
error is 7.44 (aggregate 6.78, paint 7.01). On the 930-frame encoded
comparison the complete frame went from 10.993 to 10.463 levels and
the temporal brightness residual from 4.643 to 4.600. Exact equality
went from 0.26172% to 0.26149%, with 43.91% within eight levels in all
channels. The held-out cameras still image the same site.

An additional four 1080p runs alternating the old and textured versions
on the same GPU gave 0.394–0.397 ms for the original airport pass and
0.336–0.337 ms for the textured one. Overall GPU rates were 613–617
and 630–646 frames/s. Power and host load differ across runs. Compare
within a session, not across the two experiments.

## Compacted approaches and turning traffic

The low sun picks out a bright curve through the paved taxiway into the
runway. Away from the grey binder the pasture stays much darker. For a
roughness prior use the weathered asphalt sample in [Schläger et al.,
v2, 2026, CC BY 4.0](https://doi.org/10.25835/aq5cdmx7). Run
`python3 research/traveler/asphalt.py brdf_data_am15g.csv` with that
dataset. Fit a diffuse term with backscatter, then add a separate
dielectric Smith-GGX reflection. Withhold the entire highest incidence
ring (143 of 1,259 measurements). The RMS error there drops from
0.00538 to 0.00239 sr⁻¹. Use the all-sample roughness 0.512 for compacted
taxiways. The sample comes from reclaimed material. Neither the absolute
strength nor the response at the even lower sun in the flight is known.

For the runway itself, distinguish low-speed turns, centreline traffic
and loaded main wheels. Follow each possible circular turn to a point
seven metres beyond the verge. Look up both endpoints in the filtered
survey of compacted surfaces. Concentrate the turning pressure near the
strip ends. This estimates a traffic distribution. It cannot identify
individual wheel paths or distinguish every driveway from an entrance.
Fit separate azimuth widths for aggregate and worn lanes using the six
calibration views above. Estimate the local display response from the
difference of two renders at ±25% pavement radiance. Suppress diffuse
light under deposited rubber while retaining the directional reflection.
This keeps the broad shimmer through a turn without carrying closely
spaced, heavily worn tyre lines all the way to the start of the strip.

With the [repainted threshold](markings.md), compare to the prior
material and paint in the same scene. Use native pre-encode glasses
output and the visible-runway sampling described there. Across every
whole second from 0 to 30 the mean absolute RGB error falls from 6.31
to 5.69 levels. It falls from 9.21 to 5.03 on the first 38 m of
pavement and from 6.10 to 4.48 within 1.5 m of centre beyond station
270. A second set of 15 views over the threshold and rollout gives
6.79 to 6.38, with little change on the rollout alone (5.82 to 5.79).
The sunward tyre tracks still lack the extreme brightness variations
visible in the film.

## Sunward wheel tracks

The film shows short silver streaks amongst dark rubber. Their contrast
depends strongly on direction. Use [anisotropic Smith-GGX](https://jcgt.org/published/0007/04/01/paper.pdf#page=2)
in a tangent frame aligned to each runway. The reflection has a wider
spread across the wheel path than along it. Against the full three-axis
formula in double precision, the reduced two-projection calculation in
single precision agreed to 4.2 × 10⁻⁶ relative on 200,000 random pairs
of unit directions above the horizon (cosines ≥ 0.001).

[Recent work on glints](https://researchportal.ip-paris.fr/en/publications/evaluating-and-sampling-glinty-ndfs-in-constant-time/)
models discrete facets in position and angle. Here the resolved features
are centimetre-wide burnished ribs. Filter their coverage on the curved
tyre path and fade the microstructure as the footprint approaches the
track dimensions. Age, slip, local break-up and bend vary per path.
Estimate loaded lane widths and colour using seconds 19, 21, 22, 24,
27 and 29. The local geometry and colour remain estimates.

Within 85 m of the eye, on unmarked pavement up to 5 m from the centre
and beyond station 270, compare luma eight pixels apart horizontally at
whole seconds 18–30. For rays over 9° towards the sun from the runway
heading, the 95th / 99th percentiles are 22.0 / 41.1 levels on film,
5.2 / 9.4 before these pavement changes, and 13.8 / 29.8 with glints.
Over 7° the other way the corresponding numbers are 3.9 / 6.7,
2.9 / 4.0 and 4.0 / 6.6.

Check ten-frame sequences starting at frames 245, 299, 377, 409, 462,
496, 525, 558, 594, 650, 735, 813 and 877, with the same pavement
sampling as above. Across 8.32 million visible samples, the combined
changes including arrows lower RGB error from 6.83 to 6.33 and temporal
luma error from 3.70 to 3.31. On the sunward subset including paint,
the changes increase
RGB error from 9.01 to 9.25. The procedural highlights do not coincide
with the photographed ones. Their mean frame-to-frame brightness change
is still only 2.94 levels against 5.82 on film.

On a Radeon 780M, alternate original / revised / revised / original
materials with identical markings, 160 frames from 453 at 1920×1080.
The airport compute pass took 1.045 / 1.042 / 1.063 / 1.009 ms.
Other stages also vary with host load.

## Paint wear

The average colour of the transverse arrows already agreed within one
luma level. The sunward threshold stripes were too bright and the centre
dashes too even. Broaden the paint's dielectric reflection and let wheel
traffic leave filtered longitudinal streaks. Evaluate variation per
material before applying fractional paint coverage. At every other frame
of the same bursts, on the dashes at least 10 cm inside the stroke, the
80th percentile eight-pixel luma change rises from 1.0 to 4.0 against
6.1 in the flight. Inside the threshold stripes away from the sun it
rises from 1.7 to 3.0 against 3.0. Several painted surfaces still lack
the bright and dark extremes visible in the recording.

Across all 130 frames, the threshold region (210–270 m) improves from
7.96 to 7.19 RGB error. Whole-runway error falls from 6.33 to 6.18.
Temporal error rises from 3.31 to 3.36. The frame-to-frame brightness
change on the threshold region rises from 4.87 to 5.04 against 5.37
in the recording.

## Refit after measuring the sun

The measurements above used the original 9° sun. With the direction
inferred from the propeller shadow (roughly 22° elevation), the
azimuthal width required to preserve the peak is narrower than the
underlying aggregate lobe. Share a second Smith-GGX binder response
between aggregate and polished tracks. This extra concentration can
coexist with the rough, broad return of the stone. The directional
terms use the same local normal, visibility and light for either
direction of travel.

Estimate the local display slope from paired ±18% pavement radiance
renders. Fit the source, sky and lobe weights by robust least squares
at frames 0, 90, 180, 210, 300, 360, 420, 480, 570, 630, 660, 720, 810
and 870, excluding paint, clipped shoulders and distant surfaces.
The coefficients include the daylight colour and intensity. The
photographs cannot separate illumination from material reflectance.
The fitted binder roughness is 0.411 on the runway and the measured
taxiway proxy remains broader at 0.512. The spin-up ribs have GGX
widths of 0.392 across and 0.288 along. The same 200,000-pair check
gave a worst relative error of 5.9 × 10⁻⁶.

Check frames 390, 423, 447, 468, 492, 510, 522, 555, 579, 618, 654,
702, 789, 861 and 888. These views were separate from the fit above
and were also used to compare glint widths. The eight-pixel sunward
contrast has 95th / 99th percentiles of 24.0 / 44.0 in the recording,
15.6 / 32.7 at low sun and 24.0 / 45.1 with the revised sun. Looking
the other way, the corresponding values are 4.0 / 6.9, 4.0 / 6.0 and
5.0 / 8.0. The comparison includes the accompanying atmosphere and
glazing revisions. Mean absolute RGB error at the threshold falls
from 7.80 to 7.50. It rises from 5.60 to 5.95 beyond station 270,
and from 6.01 to 6.17 overall. The stronger streaks remain imperfectly
placed. These are intermediate material comparisons, before the final
scene integration.

For the same 130 moving frames as above the revised sun, atmosphere,
glass and pavement together give 6.31 RGB and 3.42 temporal luma
error. Across 160 frames from 453 at 1920×1080, the Radeon 780M airport
compute pass took 1.059 / 1.063 / 1.070 / 1.077 ms in low / revised /
revised / low sun order. Oblique and reciprocal free-camera views
provide additional visual checks without the recording pipeline.

[Rubber, mineral chips and runway glare](aggregate.md) revisits the
wheel tracks with signed contrast, directional measurements, a moving
inspection close to the surface and all 930 frames of the landing.
