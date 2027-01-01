# Two rolls around the windshield bow

The [pilot sequence](https://youtu.be/SvJ_o_QdmI0?t=118) shows a second
dark groove up the post in the bank. As the horizon passes the elbow, the
whole band takes on blue sky light. In ec6a76e the lower bead was too faint
and blue, and the band across the top stayed too dark. The independent edge
measurement below put the remaining silhouette error at about half a pixel.
Changing only the opening could recover very little of the interior error.

## Physical interpretation

* The [AA-5 manual, chapter 56](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=654)
  treats the windshield and bow as a bonded assembly. The
  [replacement sheet instructions](https://www.glapinc.com/instructions/pdf/A10.pdf#page=2)
  put the bond layer on a submillimetre scale and describe abrasion next to
  the joint. [FletchAir's catalog](https://www.fletchair.com/catalog/catalog_complete.pdf#page=29)
  shows both a double bead for the AA-5 series and a single bead for early
  aircraft. The exact extrusion and the division between adhesive, trim
  and weather seal in this aircraft remain unknown.
* Use the two ridges in the images as an effective section. Their crests
  are at 30% and 73% across the 22–29 mm surveyed seat. Lift the section
  3.35 and 3.65 mm along the socket normal. The compressed centre is
  1.1 mm high. Extend the feather edge 0.13 mm over the clear opening
  based on the median contour residual divided by the projected response
  to 0.1 mm additional overlap. Apply the same section around the far post
  with the opposite winding. Both ends of the loom remain inside the
  gasket. All 24 end ring vertices were screened by seal triangles from
  all 930 recorded eyes.
* Following the [horizon integral of Jimenez et al.](https://www.activision.com/cdn/research/Practical_Real_Time_Strategies_for_Accurate_Indirect_Occlusion_NEW%20VERSION_COLOR.pdf#page=4),
  compute visibility at mesh creation. Locally extrude the section along
  the strip. Let x be the direction across the strip and y the direction
  along it on the projected unit hemisphere. A horizon with cosine c
  leaves x from zero to c√(1−y²) on that half disk. Integrating a uniform
  source gives a visible fraction c. A broad source weighted by 4x² gives
  c³. Average both sides with weights 0.55 and 0.45 for the two sources.
  This estimate misses light along a tight longitudinal bend.
* Separate the rough dielectric highlight and the body response, as in
  [OpenPBR's dielectric slab](https://blog.selfshadow.com/publications/s2025-shading-course/openpbr/s2025_pbs_openpbr_notes_v1.3.pdf#page=24).
  Two cone moments approximate the daylight available just past the
  clear edge. Sample the live sky once per vertex in the mean direction.
  Give the scattered light a shorter attenuation length across the seat
  than the directional component. The upper bead shields the latter as
  the sun dips in cabin axes. This is an effective fit for light from
  the sheet and rubber together. It omits internal ray paths, wavelength
  dependence within each channel and a full energy balance.

The fit used a finite difference of two lighting gains through the same
camera and robust least squares on seven transverse bands. Samples came
from seconds 0, 2, 3, 5, 8, 11, 12, 14, 18, 21, 24, 27, 29 and 30.
Whole seconds 1, 4, …, 28 test the light fit. They share the original camera
solve and geometry inspection. The tests cover this one aircraft and light
environment. Both views use the same physical seal, with the usual optics
applied by the recording path.

## Reproduce

Use the [ordinary 30 Hz export](README.md) at 1920 × 1080 with
`--airfield --single --glasses --mute` for 31 seconds. The tests also
accept eleven 3 s segments named clip0.mp4 through clip30.mp4. Start
each after the first 0.2 s early and include those six extra frames.
The last segment contributes 1 s. Use a matching export method for both
builds. The measurements here used segments.

```sh
python3 -m research.traveler.bond "$SOURCE" before.mp4 after.mp4
python3 research/traveler/compare.py "$SOURCE" after.mp4
make -f Makefile -f research/traveler/loft_normals.mk \
  -f research/traveler/deck.mk -f research/traveler/seat.mk \
  build/traveler-loft-test build/survey-header build/deck-test build/traveler-seat-test build/traveler-timing
build/traveler-loft-test && build/survey-header && build/deck-test && build/traveler-seat-test
build/traveler-timing 1920 321 102 1
build/traveler-timing 1920 321 102 0
```

[bond.py](bond.py) projects 80 fixed stations using the tracked eye, with
readout. Sample the five inner rings of the old six-chord section plus
nine pixels across the opening at each station. Compare native pixels
at identical coordinates after the usual publisher exclusions. Relief
is the average luma of rings 2 and 4 minus ring 3. For the contour test
only, locate the strongest positive derivative along each normal with a
1.4 px Gaussian and a centre preference. Both films must have a peak
within 15 px, slope above five codes/px and a complete 47 px profile.

| 300 check frames | ec6a76e | f203c5a | d2b0ab1 |
|---|---:|---:|---:|
| Core RGB MAE | 7.763 | 5.240 | 5.018 |
| Aperture RGB MAE | 18.945 | 17.472 | 17.265 |
| Relief MAE | 3.567 | 4.070 | 2.422 |
| Contour median absolute error, px | .571 | .445 | .443 |
| Contour p90, px | 1.643 | 1.587 | 1.580 |
| Median overlap residual, mm | .145 | .022 | .021 |

The first section improved average appearance but the groove missed the
centre of the seat. Moving the rolls apart from the leading edge and
accounting for the two sources recovered the relief. The latch end still
gets too dark on some turns. Its check core MAE went from 8.85 to 5.48 to
6.26. The post contour median moved from 1.22 to 1.33 px even as its p90
fell from 3.31 to 3.19. Terrain, glare, free eye motion and real wear
all affect these comparisons.

For dense checks freeze the [4 × 4 ownership map](gaps.md) on ec6a76e,
assigning only Gasket to Seal and RolledEdge to Pad to exclude other
metal trim. Include both core and edge blocks. Pool all native pixels.
Temporal error uses the change in signed Y′ error at the same pixel in
successive frames with valid publisher support in both.

| 930 frames | ec6a76e | f203c5a | d2b0ab1 |
|---|---:|---:|---:|
| Seal RGB MAE | 10.304 | 8.093 | 8.032 |
| Seal RGB RMS | 15.870 | 14.339 | 14.358 |
| Seal temporal Y′ MAE | 4.406 | 4.260 | 4.242 |
| Full RGB MAE | 7.818 | 7.650 | 7.645 |
| Full PSNR, dB | 26.024 | 26.113 | 26.113 |
| Full temporal Y′ MAE | 3.696 | 3.686 | 3.684 |

All 930 frames improved in full RGB MAE relative to ec6a76e. At source
times 131 and 142 s the fixed seal region gave 11.22, 11.24, 9.69 and
7.25 codes on 56196c0, 118a3ce, ec6a76e and d2b0ab1. The first two were
single captures. Several other systems changed before ec6a76e.

The mesh adds 1,800 triangles. All 3,600 seal triangles passed the
normal check, with 100 exact flange joins. No cabin leaks appeared
across 2,193 lower and 957 upper rays. Two interleaved runs per build on
a shared Radeon 780M gave mean cabin GPU times of 0.348 and 0.352 ms
with glasses, 0.352 and 0.365 ms unaided. This small sample varies with
clock and load.
