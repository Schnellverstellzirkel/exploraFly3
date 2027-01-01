# What the cut edges reveal about the glare shield

Crop 736 × 240 at (720,840) in the [pilot's approach](https://youtu.be/SvJ_o_QdmI0?t=132)
from 132 to 138 s and in the native game from 14 to 20 s. The stud on the
small black slide loses its bright glint. A passing propeller shadow takes
the sparkle out of the cloth. Both cuts appear softer than the bright
metal trim immediately beyond them.

## Separating focus from the surface

Project the same surveyed 3D cuts through every tracked eye and sensor
readout. Use [the moving brow projection](brow.py) and the publisher
exclusions in [compare.py](compare.py). The frames are unregistered.
Hold out the middle second of each three. This tests additional motion
and illumination on the same arrival. All views share the same fitted
airframe and camera track.

The [fringe check](fringe.py) follows rising full-range Y′ through
66, 86 and 112 on the cloth and falling Y′ through 185, 145 and 91
on the metal. Interpolate the crossings along the projected normal,
keep complete ramps of 0.1–7 px, and require detections in every film.
Slow means under 1.5 px per frame across the edge. Fast means at least
5 px per frame. Metal has a different contrast range, so compare each
feature to its own recorded width.

The table uses decoded 1080p30 films. The first render is `99bca96`
and the second is `13dbff4`. The latter includes the new geometry,
pile extinction and fringe. It also includes other engine changes.

| Held median width, px | Pilot | First | Second |
| --- | ---: | ---: | ---: |
| Windshield cut, slow | 2.05 | 1.16 | 1.93 |
| Windshield cut, fast | 2.17 | 1.33 | 2.16 |
| Aft binding, slow | 2.77 | 1.06 | 2.82 |
| Aft binding, fast | 2.95 | .99 | 3.01 |
| Metal bead, slow | 1.67 | 1.57 | 1.58 |
| Metal bead, fast | 1.68 | 1.61 | 1.60 |

The biggest gaps persist at low speed. The neighbouring solid is
already close. That supports treating the flyaway fibres at both cuts
locally. The shared focus, shutter and lens model are unchanged. Median
absolute position error fell from 1.59 to 1.23 px at the windshield
and 1.33 to 1.03 at the binding. The metal control rose from .97 to
1.03 px. No changes were made to the [engine cover](enamel.md) or
the profile of the bright bead.

## From image measurements to the airframe

At the old [windshield foot](foot.md) and [binding](brow.md) stations,
take the median residual across several rising levels from 73 to 108.
Perturb each cut by a millimetre in height and along its support.
Fit the displacements through the cubic station basis with a robust
loss and penalties on changes in height, exposed width and curvature.
Retain the original shelf depths and receiver support. The new aft
heights span 3.2–8.8 mm. The windshield cut leaves 3–39 mm of exposed
seal with .8–3.5 mm of lift. The shallow viewing angle makes width
and height difficult to distinguish. These are appearance estimates.

[Khattar et al.](https://juanraul8.github.io/fabric-flyaways-rendering/)
represent individual flyaways at multiple scales. The Traveler uses a
cheaper coverage approximation for the group. Project the surface area
and the cut tangent onto the plane normal to the current view ray.
Divide area by tangent length to estimate the distance across the cut
in metres. Project the loft lift direction onto the same transverse
axis. A smooth cumulative height distribution covers both the cloth
and the adjacent strip. The loose layer is about 4 mm high, compressed
to 3.4 mm at the turned binding. Two bands of height variation follow
the cut in airframe coordinates. Individual hairs have no geometry.

The [volumetric sheen model](https://www.disneyanimation.com/publications/practical-volumetric-sheen/)
motivates attenuating the backing through a layer of fibres. Averaging
Beer transmission over exponentially distributed normal optical depths
of mean .069 gives `mu / (mu + .069)`, where `mu` is the positive cosine
between the deck normal and the eye. A broad forward phase supplements
the [existing directional nap](pile.md). This is an empirical model of
the visible return. It does not solve multiple scattering in the pile.

## The glint on the slide

The transverse dark profiles favour moving the slide 6 mm forward.
The bright point on it moves several pixels relative to the predicted
centre early in the recording. Find a compact peak with a difference
of Gaussians within 12 × 6 px either side of the projected pin.
A narrow fixed search missed bright returns during that motion.

Fit the peak as a function of the specular half vector in cabin space.
A polished flat about 3.4 mm across and a darker shank fit the taper
in the reflection as the aircraft pitches. The same fastener material
accepts a positive RMS slope for a flat. The
[Beckmann distribution](https://pbr-book.org/3ed-2018/Reflection_Models/Microfacet_Models)
with slope .070 loses its off-axis peak sooner than the first trial
with GGX tails. Masking uses the
[correlated Smith form](https://jcgt.org/published/0003/02/03/)
with a GGX approximation to visibility. The propeller can interrupt
the direct ray. On 221 held frames of the two exports above,
peak MAE fell from 62.87 to 11.71 and correlation rose from .595 to
.985. The pin's centre still misses by several pixels on some frames.

## What survives motion

The width of the cuts and the grain inside the cloth gave opposite
signals. In the first render 9.3% of the mat cells, those one cell
from another material, contributed 39% of its squared error. The RMS
detail there was **27.68** versus **17.09** recorded. More than six
cells in, it was **3.66** versus **5.06** recorded. An optical filter
strong enough to hide the cuts would also lose real detail.

[Velinov and Hullin](https://light.cs.uni-bonn.de/papers/Velinov-InteractiveAppearance-VMV2016.pdf)
describe how fibre orientation changes the directional response of
brushed pile. At grazing angles the viewer sees the sides of groups
of fibres. A field in millimetres on the mat represents locks about
1.2 × 11 mm, combed roughly along the aircraft. Its attenuation uses
both derivative vectors in these units. The coherent part of the tuft
relief falls to .58 mm. At the windshield the residual varied strongly
with the angle between the half vector and the cloth normal. A broad
GGX lobe models some fibres pressed flatter against the seal. Its
amplitude blends the projected area of the tufts with the cosine of
incidence. The observed angular dependence supports this working model.
There is no physical sample of the mat.

For the following controlled comparison, keep the same `99bca96`
[material labels](gaps.md), camera and exterior. Read the game's final
RGB before video encoding at native 30 Hz, with 12 warm-up frames at
the initial pose. Compare 3,007,218 valid 4 × 4 cells marked as pile
or slide against the decoded pilot. Temporal error is the absolute
difference of consecutive Y′ changes at the same image pixel. The
held frames exclude complete seconds during fitting, though the track
itself was estimated from the full clip.

| Cumulative change | RGB MAE | Held MAE | RGB MSE | Temporal MAE |
| --- | ---: | ---: | ---: | ---: |
| Original | 14.42 | 14.14 | 420 | 10.26 |
| Extinction, fill and phase | 12.04 | 11.84 | 345 | 10.20 |
| Fringe and refitted cuts | 11.42 | 11.31 | 285 | 9.56 |
| Slide and pin | 11.16 | 11.05 | 262 | 9.38 |
| Combed locks and compressed nap | 11.21 | 11.13 | 262 | 9.76 |

The last step deliberately restores texture. Unregistered fibres
increase absolute and temporal errors a little. The mean absolute
frame change moves from 7.40 to 8.14, closer to the pilot's 8.28.
Mean Y′ bias over all the cells moves from −4.23 to +0.06.
Edge detail falls to 20.12 and deep detail rises to 4.27,
measured as the square root of the mean within-cell Y′ variance.
The cut still looks too even and the last part of the roll lacks
some sharp, bright fibres.

As a check at low angles of illumination, follow the original mesh
at .6% steps across and 2.5% steps in depth. Keep sites over four
cells from the boundary. On held seconds, select lit samples with
predicted propeller coverage below 5% and recorded Y′ from 82 to
168. For darker samples use 30–95 Y′ and coverage above 65%.
Adjacent samples may share the same cell.

| Held cell Y′ MAE | Samples | Original | Through pin | Final |
| --- | ---: | ---: | ---: | ---: |
| Lit, cosine of incidence below .30 | 3,825 | 7.46 | 6.28 | 6.07 |
| Shadow, cosine below .30 | 128 | 7.25 | 7.10 | 7.03 |
| Lit, cosine .43–.75 | 162,986 | 9.28 | 6.76 | 7.04 |

The last step helps at the shallowest angles. At higher incidence
cosines the extra grain slightly increases absolute error.

## View changes and cost

The cabin passes the deck, seat, loft and header tests. Both the clean
and glasses builds passed Vulkan validation at 1920 × 1080. The game
and the 13-frame probe gave byte-identical stills at 15 s in each
mode. Shift the eye 64 mm left or 73 mm right, raise it by 29 mm,
and yaw the airframe −46° or +52° under the same sun. The binding
follows the curved lip at both magnifications in the deck test.
The available strip of adjacent geometry limits the width of the
fringe.

On Radeon 780M with RADV, time frames 410–505 at 1920 × 1080 after
96 warm-ups, in original, revised, revised, original order. Mean
GPU cabin time went from .382 to .412 ms clean and .363 to .393 ms
with glasses. The averages of the two whole-frame medians were
4.02 → 4.08 and 5.30 → 5.42 ms. The latter include variation in
other passes including the sensor resolve.

## Repeat

Use the [film commands](sunlight.md#reproduce) for both builds.
Make one survey from the revised geometry and use it for all films.
The video check below includes compression. The values in the
controlled table use uncompressed game frames.

```sh
make -f Makefile -f research/traveler/fringe.mk -f research/traveler/deck.mk \
    -f research/traveler/loft_normals.mk -f research/traveler/seat.mk \
    build/survey-fringe build/traveler-loft-test build/deck-test build/deck \
    build/traveler-seat-test build/survey-header build/traveler-timing
python3 -m research.traveler.fringe pilot.mp4 before.mp4 after.mp4
build/traveler-loft-test
build/deck-test
build/traveler-seat-test
build/survey-header
mkdir -p build/clean build/glasses
build/deck build/clean 1280 0 3
build/deck build/glasses 1280 1 3
build/traveler-timing 1920 410 96 0
build/traveler-timing 1920 410 96 1
```
