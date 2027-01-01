# Traveler glazing and hardware in motion

The source is the [pilot's Kerrville landing](https://youtu.be/SvJ_o_QdmI0?t=118)
from 118 through 149 seconds, 1920 × 1080 at 30 Hz. The bright port corner
looks white in some frames. On a head turn, the dark seal separates from
the narrow shining strip, a darker streak stays registered to the acrylic,
and short bright scores come and go. The two leads also cross and separate
inside the windshield opening. In the previous engine they often read as
one wire. A triangle from the roof fan even covered part of the window.

## Physical model and limits

* The [rig survey](rig.md) supplies the cabin axes, edge splines and plane
  of the port light. The port rail now meets all six segments of the
  cambered return. A folded lip extends up to 1.5 mm into the opening.
  The far window uses its own plane behind the opposite post. Rays use
  separate charts, fading wear at the joint. Free look moves the origin
  as well as the ray.
* [PBRT's thin dielectric](https://pbr-book.org/4ed/Reflection_Models/Dielectric_BSDF)
  sums the internal reflections of an unresolved pair of faces. Evaluate
  each polarization's transmission as `(1-R)/(1+R)` before averaging.
  With the [PMMA proxy](https://www.shimadzu.com/opt/products/ref/ref-app03.html)
  at index 1.493, the simplified expression for the side lights agrees to
  6e-16 over 10,001 uniformly spaced incident cosines in double precision.
  The clean sheet passes 92.5% at normal incidence. The fitted off-sun
  attenuation brings the port and starboard lights to about 84% and 86%.
  [FAA measurements on other aircraft](https://www.faa.gov/sites/faa.gov/files/data_research/research/med_humanfacs/oamtechreports/200720.pdf)
  give 82.8% ± 4.6% over 400–600 nm. This only checks scale. The glazing
  of the recorded aircraft has no measured spectrum here.
* [Gu et al.](https://diglib.eg.org/items/2211d001-3ee3-4228-aa34-ccf479ef29ad)
  motivate a spatially varying scattering layer. The existing glass atlas
  resolves the narrow lobes using groove orientation and projected area.
  One extra mip read on the port side estimates local deposit density
  over 9.6 mm. A tapered wipe along the inside shoulder changes forward
  scatter and transmission. Its origin and direction were estimated from
  the streak projected into cabin metres. The residue type is unknown.
  Light reaching it is screened by the retainer. A separate response
  follows the acrylic bond on the curved forward chart. Its cubic follows
  stations 5–16 of the surveyed arch to within 1.9 mm in height.
* [Kneiphof and Klein](https://cg.cs.uni-bonn.de/publications/kneiphof-2025-real)
  model glints under extended illumination. This implementation uses only
  a deterministic approximation for the small turned features. The bezel
  response follows the edge tangent and is integrated over the pixel's
  cross-strip width. For the compass beads and studs the variance of the
  two linear normal slopes broadens the reflected lobe. Reflection doubles
  the angular spread, giving a contribution of `(|dx|² + |dy|²)/6` in
  cosine distance. The domed instrument cover reflects broad cabin sources
  according to the view. The [fixed aircraft index and rotating compass
  card](https://www.pai700.com/) use the same airframe heading as the panel
  rose. The old shaft differed by 0.721–0.741° across the 930 poses.
* The lead fit uses paired troughs in luma profiles, six survey poses,
  robust least squares and a depth constraint from the curved screen.
  Nineteen stations now carry both bends at a 1.55 mm depth offset.
  Sampling 14,400 centers per conductor gave at least 1.278 mm between
  the curves for radii of 0.63 and 0.58 mm. The loom ends enter the gasket.
  The actual routing behind it is unknown.

No image of the pilot or the airfield is sampled by these materials.
The same glass acts on the exterior in the unaided and recording paths,
including the propeller. The point-spread function, exposure and colour
processing are separate camera effects.

## Reproduce

From the repository root, with the local source movie, NumPy, SciPy, OpenCV
and FFmpeg, use the [ordinary export](README.md) and these checks.

```sh
build/fly --airfield --glasses --film approach.mp4 --fps 30 --seconds 31 --mute --size 1920x1080
python3 research/traveler/compare.py "$SOURCE" approach.mp4
python3 research/traveler/screen.py "$SOURCE" approach.mp4
make -f Makefile -f research/traveler/deck.mk build/deck-test
build/deck-test
make -f Makefile -f research/traveler/lab.mk build/traveler-timing
build/traveler-timing 1920 390 120 1
```

[screen.py](screen.py) samples native pixels at the same projected
coordinates in both movies. It clips only out-of-frame points and the
publisher graphics in [compare.py](compare.py). The wire strip uses the
earlier profile for both versions. The study also accepts matching
directories of `f118.png` etc. The six fit times were 118, 124, 131, 134,
137 and 142 s. The eight checks at 126, 127, 129, 133, 135, 136, 138 and
148 s withhold the appearance fit. Both groups share the tracking solve
and the aircraft.

## Measurements

Native detail checks at 131 and 142 s use the two existing single-frame
captures for the early builds. The later test rendered through
`Approach::record` with 12 repeats of the first pose for warmup. The
later build includes other changes to the field and the sensor. Values
are pooled absolute RGB errors in 8-bit codes.

| Build | Frame | Retainer | Moulding | Forward bond | Wire | Compass rim |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 56196c0 | 9.573 | 47.69 | 16.17 | 19.57 | 41.67 | 33.01 |
| 118a3ce | 9.575 | 47.68 | 16.19 | 19.58 | 41.67 | 33.01 |
| 6857c7d | 9.156 | 30.18 | 9.28 | 9.31 | 18.21 | 28.30 |

The controlled movie comparison below uses 5f4a343, which already has
the lead reconstruction, and 6857c7d. The latter adds only the glazing,
port rail and hardware work to that build. Both use the same original
low solar elevation. All 930 frames contribute.

| Region | Before | After |
| --- | ---: | ---: |
| Port opening, lower | 11.32 | 12.27 |
| Port opening, upper | 12.18 | 13.44 |
| Retainer | 48.49 | 30.75 |
| Moulded land | 16.44 | 11.08 |
| Forward bond | 18.23 | 11.94 |
| Nearby sky | 8.18 | 7.79 |
| Leads | 20.38 | 19.81 |
| Compass rim | 37.99 | 34.94 |
| Four stud regions | 14.11 | 13.13 |
| Frame | 10.105 | 9.805 |
| Temporal luma | 4.304 | 4.266 |

PSNR rose from 23.15 to 23.55 dB. The fraction within 16 codes on all
channels rose from 78.70 to 79.10%. Within eight it slipped from 45.11
to 44.99%. The clear part of the side window still has a considerable
angular brightness error. The real glints and reflected detail are
more varied. The first bolt is partly obscured by the publisher graphic.

In two unencoded 18-frame bursts beginning at 131 and 142 s, the wire
region (688–1199, 38–299) gave temporal luma MAE 1.88 and 2.07 against
2.61 and 2.61 before the wire refit at 9ffdba3. During a separate
28-frame 59° left glance, a 110 × 52 mm patch on the port light was
projected through each actual eye pose. Where visible in consecutive
frames the 99th percentile of absolute luma change was 11.0 codes in
glasses and 8.9 unaided. This includes motion, exposure and readout.
Six additional glances included the opposite wing, sill, overhead and a
2× view through the return. The deck test found zero leaks across 957
roof and 2,193 lower cabin probes and checked 930 recorded and 930
stress poses.

Four interleaved runs per build on a shared Radeon 780M, 1920 × 1080
with glasses, frame 390 onwards, 96 warmup and 120 timed frames each,
gave median GPU times of 4.607 and 4.619 ms. Median combined cabin and
airport stage means were 1.350 and 1.349 ms. The differences are inside
the run-to-run spread.

## Elevated sunlight and a moving eye

The [blade shadows](sunlight.md) place the source about 22° above the
horizon. At that height the isotropic windshield model lost much of
the light below the sun. For unit sight and light vectors, half their
squared separation is `1 − μ`. Reducing its vertical component to 36%
in cabin axes broadens the scattered light across horizontal wear.
Both the resolved grooves and the unresolved veil use this angular
distance. The solar core stays round. [Werner et al.](https://arxiv.org/abs/1705.06086)
explain the directional response of individual scratches. This fit
leaves out coherent diffraction. The wear orientation and angular width
are estimates from the images.

The retainer illuminates the shoulder most strongly. A warm component
peaks toward the sun and a wider component gathers the blue sky. A
single colour gave the distant terrain a pink cast on a left glance.
The boundary between panes follows the curved arch and the straight
post down to the sill. The plane of its lower section contains the
nominal eye, the midpoint between the first flange and trim stations
and the midpoint of the two post feet. Sampling 70 points on the side
edge of the post over 930 recorded poses gave 58,294 of 65,100 rays in
the blend or on the front chart before the change and zero after.
In 68 free glances the count fell from 4,326 of 4,760 to zero. These
geometric probes include positions outside the field of view.

Both movies below use the joint sun, angular response and pre-final
pavement from the shadow comparison. The second adds the lower post
boundary, side illumination falloff and tint, warmer forward gasket and
flared retainer. For the ground sample, `screen.py` takes rays through the
surveyed port opening with a vertical component below −0.01 at unit
camera depth. No image colours determine the selection.

| Mean absolute error in codes, 930 frames | Before | After |
| --- | ---: | ---: |
| Port ground, 96,505 samples | 17.87 | 11.38 |
| Lower port | 8.53 | 8.66 |
| Upper port | 6.68 | 6.76 |
| Retainer | 30.35 | 28.03 |
| Forward gasket | 8.90 | 8.39 |
| Forward bond | 12.49 | 12.51 |
| Frame RGB | 9.654 | 9.646 |
| Temporal luma | 4.059 | 4.060 |

The roll into the upper flange shifts and widens the bright strip.
Changing that response alone reduced retainer RGB error from 30.57
to 27.82 on the six stills used to fit it and from 28.69 to 27.53 on
the eight checks. In the two 18-frame bursts the same region improved
from 28.36 to 24.62 and 30.91 to 23.18. Tracking the strip in cabin
coordinates gave temporal luma errors of 7.01 and 7.33 against 7.52
and 7.74 previously. The real strip still varies more with motion.

Repeating the 59° glance gave 99th percentile changes of 6.22 codes
in glasses and 4.29 unaided. At the 99.9th percentile these reached
16.57 and 47.05. Every change above 30 occurred in a 12 × 5 mm corner
of the patch next to the retainer. Six additional airborne attitudes
per mode tested the beam, opposite wing and view away from the sun.

For timing, the control retained the low-angle glass settings under
the new sun. The same four-run 780M protocol above gave 4.554 versus
4.522 ms median GPU time and 1.375 versus 1.385 ms for cabin and
airport together. Both differences fit the run-to-run spread.
