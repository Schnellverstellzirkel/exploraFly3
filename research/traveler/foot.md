# At the foot of the windshield

Watch five consecutive frames of the [pilot’s approach](https://youtu.be/SvJ_o_QdmI0?t=128)
from 128.10 s. Crop 1160 × 96 at (760,984) and compare with the game
from 10.10 s. The mat leaves a varying amount of dark seal exposed beside
the curved bright bead. The small tapered fitting also appears at
[16.67 s](https://youtu.be/SvJ_o_QdmI0?t=16), 45 s, 76 s and 88 s.
Its length stays roughly constant as the sun moves in the cabin frame.
The glint near its broad end fades on rollout.

The [AA-5 series manual](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=655)
shows the windshield seated with sealant and fasteners on the upper
forward fuselage. It also describes [sliding defroster doors](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=476)
in this area. The fitting’s exact identity is uncertain. Model its
measured shape as an 81 mm tapered slide with a 5 mm pin on the near
slope. It has no control input or simulated defroster function.

## Geometry

Project the original 16-station survey with the tracked eye and rolling
readout. Along each image normal, measure the steepest drop across
two pixels near the joint. Interpolate the 135-code Y′ crossing and
the subsequent return to 91 at the mat. Remove the publisher marks
and reject clipped crossings. Use the first and third second in each
three for the dimensional fit. Move the stations vertically and along
the first row of the old deck loft to estimate how many pixels per
millimetre each shift contributes. Convert the median crossings to a
trim drop, rubber margin and pile lift at 2% increments across the
visible span. Width and lift trade against each other at grazing
angles. The selected margins span 3–39 mm and the lift spans 1–3 mm.

The bead has a 3 mm quarter-round profile and samples the reflected
sky. A beam reaching the trim can be interrupted by the propeller.
Normal derivatives broaden the small solar highlight, using the
footprint principle of [Tokuyoshi and Kaplanyan](https://jcgt.org/published/0010/02/02/).
The pin shares the fastener material and the cloth keeps its
[directional pile response](pile.md) up to the narrow tuft margin.
The receiver retains the same support under its pad.

## Motion checks

Compare `30a51e8` and `2de4009` on the same recorded track. The first
pair below uses the middle seconds omitted from the dimensional fit.
The second pair omits the 12–16 s material trial. These subsets overlap.
Errors are limited-range Y′ MAE unless indicated. The strips include
every valid image sample irrespective of edge detection.

| Measurement | 300 frames outside fit | 810 frames outside trial |
| --- | ---: | ---: |
| Crossing, median absolute px | 1.10 → 0.80 | 1.13 → 0.82 |
| Dark width, median absolute px | 4.06 → 1.12 | 4.00 → 1.25 |
| 42 px strip | 21.64 → 16.64 | 22.20 → 17.41 |
| Consecutive change on strip | 5.14 → 5.06 | 5.33 → 5.26 |
| Bead | 37.66 → 29.64 | 39.30 → 31.07 |
| Seal | 32.45 → 18.96 | 32.31 → 19.68 |
| Mat | 14.17 → 13.08 | 14.46 → 13.56 |
| Fitting neighborhood | 35.29 → 24.25 | 34.94 → 25.31 |
| Consecutive change near fitting | 5.14 → 5.56 | 5.50 → 5.90 |

Of 132,728 pilot crossings in the first subset, 130,935 old and
131,086 new profiles yielded a corresponding edge. Over all 930
frames RGB MAE fell from 9.182 to 9.091, PSNR rose from 24.49 to
24.70 dB and temporal Y′ MAE fell from 3.927 to 3.900. The bead
still drifts by several pixels near the ends of the clip. The pin
misses some bright glints and the rendered cut is too crisp.
There is no independent validation of physical dimensions.

Repeat the [brow tests and exports](brow.md#repeat) using the
matching builds. To save the pilot observations for an independent
registration check, add `--observations .cache/seam.npz` to

```sh
python3 -m research.traveler.foot pilot.mp4 earlier.mp4 revised.mp4
```

The optional file contains 566 stations and 400,605 valid crossings
on this track. Add `normal * edge[..., None]` to `projection` and
subtract half a pixel for OpenCV coordinates. All 930 recorded and
930 stress poses passed the deck checks. The Wyvern cabin and glazing
shaders remained byte-identical. With 96 warmups and 96 measured frames
from frame 410 in A–B–B–A order on a Radeon 780M, mean cabin time rose
from .291 to .296 ms clean and .284 to .291 ms with glasses.
Full-frame medians averaged 3.627 → 3.630 and 4.718 → 4.798 ms.
The two baseline glasses medians span 4.604–4.832 ms.

## Separating the sill from the bright forward roll

The low trim shifted in opposite directions during early and late head
turns in `8f30ae4`. Check the first five frames at 121 and 146 seconds
of the pilot movie against 3 and 28 seconds in the F4 export. Reproject
the same sixteen-station curve one percent farther along each survey
ray. Its change along the image normal estimates the sensitivity of the
bead position to depth. Fit each station on the outer two seconds of
every three using a robust loss with a 1.1 px transition. A free image
offset with a .8 px prior leaves 1.128 px mean absolute error on held
crossings. Adding sine and cosine at twice shaft phase gives 1.130 px.
Adding fractional depth with a .02 prior instead gives .757 px. This
supports a static parallax correction. It provides little evidence of
engine vibration.

The unconstrained solve would displace much of the centre forward by
150–180 mm, putting the bead into the engine compartment. The [station
drawing](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=50)
puts the firewall at FS 50, 1.077 m behind the propeller in this datum.
Use smooth displacements up to 78 mm forward and lower the roll along
the measured bearings. Keep the 3 mm curl behind the firewall, turn
the rubber down to the original sill and include the short leg under
the raised fold. The deck and radio supports stay put. The exact
glazing section remains uncertain. Even a nominal .250 inch
[replacement windshield](https://lpaero.com/wp-content/uploads/2019/09/LP-Aero-Plastics-Catalog.pdf#page=79)
can change the apparent shape by [refraction](https://isprs-annals.copernicus.org/articles/V-2-2022/9/2022/).
The fitted dimensions include any remaining camera and optical errors.

```sh
python3 -m research.traveler.sill pilot.mp4 before.mp4 moved-roll.mp4
```

Compare `8f30ae4` to the moved roll on the same 930 poses. Keep the
central span .12 to .68 of the original survey and score the eight
native pixels straddling it. Of the 300 held frames, the paired edge
sample counts are 126,704 and 126,669. Median and 90th-percentile
absolute errors fall from .754 / 2.678 to .628 / 2.092 px. The eight
pixels' Y′ MAE falls from 28.51 to 25.29 and RMS from 42.95 to 37.65.
The exposed seal width gets worse, from .912 / 3.079 to 1.001 / 3.487 px.
Another radial fit leaves .747 px mean residual. The geometry accounts
for part of the parallax.

The fixed [joint and joint-edge regions](gaps.md) together improve
from 29.039 to 27.540 RGB MAE and from 23.130 to 22.374 temporal Y′
over all frames. At 13–19 seconds RGB MAE rises from 26.568 to 26.814.
The deck, orientation, seat, receiver and off-axis checks in
[enamel.md](enamel.md) pass. Mean cabin cost over interleaved runs on
a Radeon 780M was .411 → .406 ms clean and .382 → .390 ms with glasses.

## Keeping the section round through the shoulders

The earlier extrusion held a 3 mm quarter-circle in a fixed vertical
plane. At the shoulders the seat turns toward the pilot and this plane
cuts obliquely through the trim. For each of the 91 stations, project
the four chords onto the plane normal to the tangent of their lower
edge. Divide their summed lengths by 8 sin(π / 16). The old effective
radius fell to 1.475 mm near an end. Between 10 and 22% across, the
median was 2.399 mm. This also made normals on adjacent vertices turn
abruptly on the port side.

Take the tangent along the seat. Cross aircraft up with that tangent to
get the outward direction and cross the tangent with outward to complete
the section frame. A 3.25 mm trim in this frame measures 3.248–3.250 mm
by the same test and stays at least 4.73 mm aft of FS 50. Lower the
centre by .20 mm and update the four port drops from 14 to 20% of the
loft, where the normal changed most.

Estimate these drops from crossing errors on the training seconds.
Move each station down 1 mm and project again to estimate sensitivity.
Use a soft L1 loss at .85 px and give each group of 70 correlated
samples the weight of one observation. Set prior scales of .20 mm on
station changes and .35 mm on second differences. Round the four
corrections toward zero to −.2, −.3, −.4 and −.1 mm. A circular 3 mm
alternative was close, with held joint RGB MAE 27.841 and temporal Y′
22.588. The wider section gives lower temporal error and RMS. These
sizes remain estimates. Neither change moves the mat or its supports.

Apply the [normal filtering principle](https://jcgt.org/published/0010/02/02/)
to the sky opening over this small radius. The derivative of a cubic
smoothstep centred on zero with half-width h has variance h² / 5.
One pixel samples additional variance |∇n_z|² / 12 in the normal's
up component. Add the variances and use the equivalent half-width.
Keep coarse normal relief and increase the grazing return of the exposed
rubber. All image measurements stay in the offline test.

```sh
python3 -m research.traveler.sill pilot.mp4 before.mp4 revised.mp4 --profile
make -f Makefile -f research/traveler/loft_normals.mk build/traveler-loft-test
build/traveler-loft-test
```

Compare `5efadd6` to the revised section at 1080p30. Use the same
[geometric labels](gaps.md) frozen at `8f30ae4`. Check moving native
crops starting at (888, 976) in frame 110 and (1126, 846) in frame 458,
794 × 104 px each. Paired values below are RGB MAE and temporal Y′ MAE
in the joint and adjacent edge regions.

| Portion | Before | Revised |
| --- | ---: | ---: |
| 0–6 s | 43.196 / 26.708 | 42.712 / 26.146 |
| 6–13 s | 24.285 / 18.753 | 23.309 / 18.623 |
| 13–19 s | 26.844 / 26.932 | 25.500 / 26.097 |
| 19–25 s | 20.519 / 18.174 | 19.884 / 17.631 |
| 25–31 s | 22.461 / 20.999 | 21.596 / 20.513 |
| Held seconds | 28.896 / 23.083 | 27.861 / 22.459 |
| Full sequence | 27.570 / 22.427 | 26.678 / 21.916 |
| Entire frame | 7.125 / 3.580 | 7.119 / 3.577 |

Across the held profile, the median crossing error changes from .629 to
.623 px, p90 from 2.094 to 2.120 and gap error from 1.001 to 1.009.
Align each measured 135-code drop and require more than 7 px of dark
seal in both movies. On 57,974 revised pairs, 7 px below the crossing,
the model median is 61.2 versus the pilot's 60.5. The old model gave
56.0. Two pixels below, it is still too bright at 65.8 versus 48.1.
Two pixels above, the bright roll falls to 210.1 from 213.4, against
222.4. The blue fringe and some early drift remain visible. Reducing
the underside radiance nearly to zero in a separate trial left the
near-edge dip too bright.

The 1,020 gasket triangles retain their winding. Minimum alignment
between vertex and face normals rises from .689 to .950, and between
adjacent normals from .382 to .883. The [deck checks](enamel.md) and
four displaced-eye views pass with the same vertex and index counts.

On the Radeon 780M, the [interleaved timing runs](enamel.md) gave
mean frame medians of 4.007 → 3.946 ms clean and 5.041 → 4.940 ms
with glasses. Mean cabin cost was .412 → .404 and .383 → .374 ms
respectively. The two glasses controls alone span 4.790–5.292 ms,
so the timings do not establish a speed change.

The [coaming study](coaming.md) uses moving blade shadows to locate
the cloth behind this roll and checks both edges of the exposed rubber.
