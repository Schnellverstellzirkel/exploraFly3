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
writes 92 and 33 strokes respectively in 2,402 compressed bytes. The two
counts follow an eight-byte `EFINK001` magic. Each stroke stores two
stations, then left and right X at the first and last station, all little
endian binary32.
