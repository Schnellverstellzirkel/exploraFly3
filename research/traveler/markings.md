# Recovering vector paint from survey pulses

The calibration target is the worn pavement visible from the aircraft.
A schematic stencil alone cannot locate it accurately. Following the
[airborne lidar linear feature study](https://rosap.ntl.bts.gov/view/dot/18475/dot_18475_DS1.pdf),
inspect the intensity channel in addition to elevation. Work in the same
two strip coordinate systems as [the grade model](grade.md). Use
[FAA AC 150/5340-1M figure A-6](https://www.faa.gov/documentLibrary/media/Advisory_Circular/150-5340-1M-Chg-1-Airport-Markings.pdf#page=124)
as a shape prior for the four digits. The resulting graphic is a game asset,
unsuitable for navigation or measuring a real airfield.

Run `retroreflectance.py` on the directory of [source LAZ tiles](canopy.md).
For each scan, estimate the local background on two unpainted lanes beside
the dashes and divide out its variation. Fit a blurred interval to the
irregularly sampled returns by robust regression. Its five parameters
are location, width, offset, gain and blur. Measure one axis inside the
other and exclude the ends from width estimation. Large bright blocks use
raw returns to avoid normalising by a partly painted lane.

Both strips together supply 270,503 classified ground pulses. The table
compares the constrained layout with individual interval fits to the same
data. It measures internal consistency. Survey error, gain saturation,
stroke wear, estimated letter shapes, and changes between survey and film
can all produce larger real errors.

| Group | Count | Median apparent width (m) | Median absolute lateral / end residual (m) |
| --- | ---: | ---: | ---: |
| 12/30 dashes | 24 | 1.067 | .049 / .260 |
| Threshold bars | 16 | 1.783 | .024 / .190 |
| Aiming blocks | 4 | 6.150 | .044 / .049 |
| 03/21 dashes | 17 | .873 | .037 / .341 |

The layout uses common pitches and widths where possible. One affine
offset per strip absorbs slow drift. The brightest centre stripes measure
wider in the laser return than their nominal painted core. Use a 36-inch
core on the main pavement, with the original 18 inches on the narrow
approach arrow shafts. The first pair of aiming blocks measures −10.381
and +10.431 m across the strip. Anchor the long sides at a common 10.4 m
offset from the paint axis. Break the cadence independently at midfield
on the two strips.

`markings.py` holds the interpreted dimensions in metres. It splits the
shapes into disjoint sweeps between pairs of linear edges, clips them to
the pavement, checks sweeps for overlap and packs the coordinates.
`python3 research/traveler/markings.py assets/kerrville.paint.zst`
writes 114 and 33 strokes respectively in 2,726 compressed bytes. The two
counts follow an eight-byte `EFINK002` magic. Each stroke stores two
stations, then left and right X at the first and last station, all little
endian binary32. A trailing bit per stroke selects yellow (set) or white
(clear), starting at the low bit and continuing across the strip boundary.
The loader also accepts the earlier all-white `EFINK001` packs.

## Displaced threshold after repainting

The 2018 survey places a 6.15 m gap between the transverse bar and the
eight Runway 12 stripes. The [USDA NAIP orthoimage via USGS](https://imagery.nationalmap.gov/arcgis/rest/services/USGSNAIPImagery/ImageServer)
(`m_2909908_nw_14_060_20220606`, 60 cm) also shows the wide gap.
[TxDOT's December 2024 maintenance scope, p. 23](https://www.dot.state.tx.us/avn/avninfo/addendum/construct/ntb4222avsami00000rbad1.pdf#page=27)
includes resealing and remarking 12/30. [FAA AC 150/5340-1M §2.5.3](https://www.faa.gov/documentLibrary/media/Advisory_Circular/150-5340-1M-Chg-1-Airport-Markings.pdf#page=45)
specifies 10 feet clear when repainting a displaced threshold.

Project lines through the stripe cores using the [camera track](README.md)
and [grade](grade.md). Locate the falling and rising luma edges on each.
At 16.4, 16.6, 16.8 and 17.0 s into the approach, median gaps in the
flight are 2.81, 2.90, 3.03 and 3.04 m. At 17.4–18.2 s the distal ends
still project within half a metre of station 265.65. Adopt 3.048 m clear
and retain that station. The inferred length is approximate. Camera pose,
motion blur and lens distortion all limit the measurement.

Check intervening views at frames 459 through 549 in steps of six. Use
1920×1080 glasses output before encoding, six frames of history, against
FFmpeg-decoded footage. Sample every other row and column of the visible
runway inside the windscreen, excluding the propeller and titles.
Mean absolute RGB error in 8-bit levels for stations 208–222 m falls from
14.67 to 12.11. Moving both ends to keep 150 ft long stripes raises
error at 260–270 m from 7.09 to 12.24. Extending just the near ends
keeps 7.09. All 16 views together improve from 8.17 to 7.88 on pavement.

The earlier arrows used a 40 ft head starting just where a 78 ft
shaft stopped. [FAA figure A-7](https://www.faa.gov/documentLibrary/media/Advisory_Circular/150-5340-1M-Chg-1-Airport-Markings.pdf#page=125)
shows the 80 ft shaft reaching 5 ft inside a 45 ft head. Keep the
surveyed shaft starts. This extends each tip 0.62 m and sets the base
of each wing 0.91 m back. The two edges can be checked independently.
At frames 450, 456 and 462 the wing bases of the last centre arrow
measured 13.25, 13.13 and 13.30 m short of the old tip, consistent
with the new 13.10 m. Place the transverse row of tips 5 ft before
the bar. This moves the bases of that row by less than 6 cm.

Test only the arrow change at 23 intervening frames (363 through 495
in steps of six). Measure inside boxes extending 2.6 m on either
side of the centre arrows over the last 17 m around each head,
and 2.65 m on either side of the four transverse arrows from station
194 to 210. Across 169,803 visible samples, mean absolute RGB error
falls from 8.21 to 7.34 levels. One frame regresses by 0.15 levels.

## Runway 12 taxiway lead-on

The 2022 orthoimage shows a narrow stripe turning onto the runway from
the left. Sample across the bright ridge in two-degree steps around
the turn. A robust circle fit gives a radius of about 30 m. The
60 cm imagery cannot establish a six-inch stripe's width. Use
[FAA §4.2.3.2.1](https://www.faa.gov/documentLibrary/media/Advisory_Circular/150-5340-1M-Chg-1-Airport-Markings.pdf#page=72)
for the 3 ft separation and the 200 ft parallel run, and the narrower
[six-inch option](https://www.faa.gov/documentLibrary/media/Advisory_Circular/150-5340-1M-Chg-1-Airport-Markings.pdf#page=74).
This puts the stripe 1.219 m to the left of the paint axis. In the
approach at 12 and 13 s the distal section projects 1.24–1.30 m left
and ends near station 97–98 m. Use a 100 ft radius, a tangent point
120 ft along the strip and a 320 ft end station. Clip the parallel
section around the white arrow. The explicit line covers only the
runway portion of this entrance. The model omits taxiway markings
outside the strip and at other intersections.

Use the [FAA P-620 yellow bounds and white reference](https://www.faa.gov/documentLibrary/media/Advisory_Circular/150-5370-10H.pdf#page=532)
as a colour prior. Approximate relative pigment response by converting
xy = (0.474, 0.445) and a 55/75 luminance ratio to linear sRGB.
The narrow line looks much paler at shallow angles. Model how random
beads obscure more pigment as the projected path length grows.
For incident or outgoing cosine c, approximate the exposed fraction
relative to normal by 2 raised to −0.30 (1/c − 1). A cosine-weighted
average approximates the incoming sky term. This is a fitted optical
depth. The [range of bead application rates](https://www.faa.gov/documentLibrary/media/Advisory_Circular/150-5370-10H.pdf#page=531)
and [TxDOT's embedment guidance](https://www.txdot.gov/content/dam/txdotoms/trf/pmh/pmh.pdf#page=77)
motivate a partially covered surface. The actual bead density and
paint formulation are unknown. Abrasion uses the same taxi turn
pressure that polishes the aggregate. Along the straight section,
account for repeated nose-wheel passes over the line.

Check 18 other frames (315, 319, 323, 327, 333, 337, 341, 345,
349, 353, 357, 363, 367, 371, 375, 389, 391 and 394) with the
revised daylight and glazing. Sample the visible pavement as above.
Stay within 40 cm of the arc or 35 cm of the straight line and
exclude the interruption for the arrow. Across 10,833 samples, RGB
error falls from 9.58 to 5.39. Within 8 cm of the straight line it
falls from 24.56 to 6.88. The corresponding change across the entire
visible runway is only 4.00 to 3.95. At 1920×1080 on Radeon 780M,
160 frames from 265 gave 1.256 / 1.280 / 1.172 / 1.158 ms for
the airport compute pass in old / new / new / old order. The
apparent mean cost of 0.019 ms is small relative to clock variation.

## Projected filter

The two columns of the local ground derivative J define the pixel square
projected into the plane of the pavement. An axis-aligned footprint drops
its shear at the very moment a grazing view produces a long, narrow pixel.
Instead retain J and solve for coverage in the unit pixel. See the
[closed-form winding integral](https://arxiv.org/abs/2610.02468) and
[Green's theorem for filtering](https://jonathanolson.net/exact-polygonal-filtering).
The strokes here have only straight edges and disjoint interiors. This
admits two useful specialisations.

* Between the station limits, coverage is a difference of two half-plane
  areas. The projection of a uniform square onto a line has a trapezoidal
  density, so the shared road-edge integral gives both in closed form.
* At stroke ends, integrate clamped horizontal position along each
  directed edge over the visible pixel height. Solve the implicit line
  equation at the midpoint and integrate the ramp using that same
  trapezoid function. Sum the four signed integrals, adjusting the winding
  for a reversed screen basis. This preserves fractional coverage at
  the ends of stripes and at corners without a texture atlas.

The result is exact for an affine footprint in real arithmetic. Curvature
within the pixel, floating point, the local surface gradient and
band-limited paint wear are separate approximations. The runtime keeps a
10,576-byte table. Eight-metre bands index the first and last possible
stroke with a lateral rejection bound. Once pavement fills a pixel the
terrain shader can omit all buried materials and roads. The loader
reverses yellow edge pairs after computing the bounds. Their integrals
then have opposite sign. Split the two colours before summing so that
adjacent white and yellow strokes in one pixel cannot cancel out.

```sh
make -f Makefile -f research/traveler/lab.mk build/survey-markings
tools/validate build/survey-markings
```

The independent CPU calculation clips in surface metres using double
precision. For 75,264 footprints and both colours on Radeon 780M,
the larger per-pixel coverage error has a 99th percentile of
0.00000114 and a worst case of 0.0000514.

For the earlier 64,000 skewed, rotated and mirrored pixels concentrated
at corners and sides, the 99th percentile absolute coverage errors were
0.00000112 on Radeon 780M and 0.0000142 on RTX 4060 Laptop. Worst errors
were 0.0000435 and 0.000135. This tests the integration, independent of
the survey accuracy. At 1920×1080 with glasses across 930 frames on
the 4060 Laptop, the airport compute pass took 0.376 / 0.399 / 0.400 /
0.373 ms in alternating old / new / new / old runs. The comparison
includes the second strip and its shoulders as well as the new filter.
