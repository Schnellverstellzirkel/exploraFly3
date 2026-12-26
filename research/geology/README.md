# Rock and snow on the fjord islands

All world measurements refer to the in-game chart. Terrain adapted from
[© Kartverket, CC BY 4.0](../../assets/SOURCES.md). The reference photos
stay local. The shaders use surveyed terrain and generated or licensed
material channels. Reproduction starts with the
[registered cameras](../matching/README.md). Invoke
`python3 research/geology/compare.py 12 frame.png` in the project
directory. Each measurement uses the photo's original sampling grid.

## 1 · Why do the streaks run diagonally?

Use the exposed bedrock at x 4, y 651 in the 718 × 1280 view of
Vatnedalsvatnet, 336 × 213 pixels. The instrumented replica of the
starting renderer produced a byte-identical PNG. For each octave, record
the RMS of a difference of Gaussian blurs on display luma, then diagonalize
the 2 × 2 second moment of the differences' spatial gradients. The weak
axis follows ridges. The coherence is the eigenvalue gap divided by the
trace. At 1 px, the reference had RMS 3.25 and coherence 0.33 at 1° from
horizontal. The starting frame had RMS 6.99 and coherence 0.46 at 42°.
Values include camera blur, compression and a small area of lake.

In a temporary diagnostic shader, read back world positions and compare
the two singular values of their screen Jacobian. Among land pixels,
the median aspect ratio was 1.99 and the 90th percentile 3.06. Median
major-axis length was 1.97 m versus 1.44 m median scalar footprint.
The existing rock test found only −0.006 luminance correlation one tile
away. Removing the fine displacement warp in isolation produced 7.00
at 43°. Removing the oblique bed shear alone gave 7.04 at 42°. Much
of the streaking follows the projection of the physical slope. Fixing
periodic repetition alone cannot fix this effect.

For a circular ray cone intersecting a tangent plane, the major axis
grows in inverse proportion to the absolute view cosine. See
[Ray Tracing Gems, chapter 20](https://www.realtimerendering.com/raytracinggems/unofficial_RayTracingGems_v1.9.pdf#page=348)
and [Ray Tracing Gems II](https://raytracinggems.com/rtg2/index.html).
Changing just the projection factor from inverse square root to inverse
cosine with a 0.12 floor gave 5.47 at 41°. Adding a further +0.74 mip
bias gave 3.70 at 34°, at the cost of blurred patches and persistent
diagonals. This rules out blur as the sole remedy.

## 2 · How much of the cliff is actually in the terrain?

The slope orientation drives projection, shading, drainage and deposition.
A ±5 m coordinate error can move a cliff by many metres in height. Before
changing the material, check the geometry under it.

### Sources and registration

Terrain in both islands incorporates [Kartverket DTM 10](../../assets/SOURCES.md)
and [Høydedata DTM](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer)
from the Norwegian national elevation model, accessed on 26 December 2026.
Adapted from [©Kartverket](https://www.kartverket.no/) under
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) and the
[publisher's terms](https://www.kartverket.no/en/api-and-data/terms-of-use).
The source terrain is reprojected, reduced, combined, shifted and given
fictional coasts. Weather, elevations and water levels describe the game.
Do not use the game data for navigation.

Use `tools/dtm` to reconstruct both assets. The Cartesian game frame has
one 4096² vertex grid per island, 10 m between vertices. Grid vertex
(2048,2048) in ETRS89 UTM 32N is E397000 N6879200 for Fjord, E379200
N6845000 for Olden. Verify [raster registration](https://www.mdpi.com/2072-4292/13/18/3581)
in each TIFF. The legacy DTM 10 represents points. The export service
represents areas, so request the 10 m footprint extending 5 m on either
side of the extreme vertices. Reverse rows once. Retain the game's
−2.5 m and −34.05 m adjustments at the coast construction stage.

* The Høydedata service uses EPSG 25833. Both request and returned TIFFs
  for the game specify 25832. As a cross-check, reproject each of
  1,048,576 positions from a 1 m 25832 tile around Vatn into a separate
  native 1 m export in 25833 using PROJ. Bilinear height discrepancies
  had RMS 0.063 m, median 0.009 m and p99 0.225 m. Independent 512²
  samples spanning each intersection of the four 2048² tiles differed
  by at most 0.000123 m. A 5 m registration discrepancy is inconsistent
  with these tests.
* At Vatn, catalog records name Møre 2018 and Møre Vest 2017 surveys.
  The legacy DTM 10 archive 6803-1 has a January 2018 file date. File
  dates need not be flight dates. Seasonal water, snow and ice, a mosaic
  of surveys and aerial interpolation errors can all change the surface.
  These numbers describe fidelity to today's retrieved 1 m model.

### Keeping the surveyed rock and a level lake

Raw terrain alone leaves tall artificial triangles in Oldevatnet. The
older hydrographic data flattens the lake but erases ledges in the rock.
[Structure-preserving diffusion](https://www.sciencedirect.com/science/article/pii/S0034425726002853)
uses optical evidence to infer missing detail. Here a second measured
height field already covers the gaps and the optical scene contains
seasonal snow. We use a constrained variant of the delta surface
method in [NASADEM](https://lpdaac.usgs.gov/documents/2237/NASADEM_User_Guide_V13.pdf#page=43)
and [TanDEM-X](https://www.mdpi.com/2072-4292/12/23/3961),
with separate water constraints informed by the
[USGS hydro-flattening specification](https://www.usgs.gov/ngp-standards-and-specifications/lidar-base-specification-appendix-2-hydro-flattening-reference).

1. Hold valid measurements fixed. Mark inland zeros, including sparse
   TIFF blocks, where DTM 10 is over 2 m. Solve the correction to DTM 10
   only there. Four-neighbour relaxation divides the sum of neighbouring
   corrections by the neighbour count plus 1/16. The weak zero prior
   reduces extrapolation inside large voids. Stop below 1 mm change or
   after 96 sweeps. This touched 6,737 Fjord and 54,728 Olden samples.
2. Grow connected level sets around flat DTM 10 cores within ±0.15 m.
   Require at least 64 cells spanning 5 or more rows and columns, and
   support from newer measurements with near-level neighbours. Estimate
   water elevation from interior samples within 5 m of the prior.
   Trim high edges and grow level shorelines up to five cells using
   the measured 1.5th to 98.5th percentile range plus 0.15 m at each end.
3. Restore the earlier median water level. Fade the bank correction over
   five cells with a cubic distance profile. Apply all edits after
   detection, giving priority to the closest water. This yields 313
   candidate lakes across 70.70 km² in Fjord and 382 across 84.22 km² in
   Olden before coastline and runtime size filtering. The lake test found
   96 runtime bodies and recovered Vatn near 1.48 km² at 796.5 m.

This leaves room for errors on gentle terrain, along seasonal inlets, at
small lakes and where flat roads touch a lake. A fixed height field also
cannot represent overhangs.

### Narrow channels over an equal lake level

The 10 m terrain can absorb a channel into its banks. The bridge at Sunde
crossed a dry saddle at +0.412 m in the first fused grid. A second check
uses the topology of river polygons. The file
[`olden-channels.tsv`](olden-channels.tsv) and the resulting terrain adapt
[N50 Kartdata](https://kartkatalog.geonorge.no/metadata/uuid/ea192681-d039-42ec-b1bc-f3ce04c189ac)
©Kartverket via Geonorge, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/),
retrieved 26 December 2026. See also [the source list](../lanes/CREDIT.md).
The input areas are Stryn and Stranda. This derivation uses the N50 water
boundaries and levels alone.

[`channels.py`](../lanes/channels.py) looks for one river polygon meeting
two distinct lakes at equal mapped heights. Both portals must pass a
local modal-elevation test against the independent DTM 10 prior. Only
verified boundaries, including river edges of stated accuracy 5 m or
better, can contribute. Of 52 river polygons, one qualified. The two
observed prior modes were 33.5 m. The 10 m rasterization contains 46
vertices, 19 of which needed a cut of more than .01 and at most 2 m.
The cuts average .758 m with a 1.400 m maximum. In a 2.7 × 3.0 km
window around Sunde, two wet components became one. The bridge
midpoint is now −.55 m before quantisation. Actual bank positions and
clearance remain uncertain at this spacing.

To reproduce the small table, obtain the two N50 SOSI archives in
[`fetch`](../lanes/fetch) with the [recorded digests](../lanes/source.sha256).
Run the `survey-relief` commands in [`rebuild`](rebuild) without the final
optional table, directing both raw outputs to a scratch directory.
Then run `python3 research/lanes/channels.py DIRECTORY`. The output
`.cache/lanes/olden-channels.tsv` has SHA-256
`bb9f2f3ec11f39d7b9fb7f3d627d787af2c95a85cb85f1eb2b760006771d2958`.
The regular terrain build reads the included table, checking every
cut against the fused grid. It needs no additional download.

### Lake outline check

Only validation uses the [NVE Innsjødatabase](https://www.nve.no/kart/kartdata/vassdragsdata/innsjoedatabase/)
polygons obtained from [map layer 5](https://kart.nve.no/enterprise/rest/services/Innsjodatabase2/MapServer/5).
Shorelines are from ©Kartverket N50, via NVE. See
[NVE open data terms](https://www.nve.no/om-nve/aapne-data-og-api-fra-nve/).
The local response digest was
`6d3b8cd265cca477cf506dbb83f4276a866e00d32477aac1a399a0f4c03eda3c`.
Fill survey rings by even-odd inclusion at 10 m vertices. Compare with
elevation masks at each source's lake level. At Vatn use ±0.19 m about
799.0 m for DTM 10 and fused, or 799.72 m for the newer source. At
Oldevatnet use the game's 34.05 m sea threshold or 35.25 m for the newer
source, accounting for differing levels in its two basins. IoU is area of
intersection divided by area of union. The interior test erodes the
mapped mask by three cells.

| Water and NVE identifiers | Survey grid km² | DTM 10 km² / IoU | Newer alone km² / IoU | Fused km² / IoU |
| --- | ---: | ---: | ---: | ---: |
| Vatn 1959 | 1.4667 | 1.3823 / .9286 | 1.4735 / .9823 | 1.4762 / .9804 |
| Oldevatnet 1805 and 27288 | 7.8980 | 7.6943 / .9653 | 7.4208 / .9233 | 7.9226 / .9837 |

Before the channel step the last cell read 7.9214 / .9838. The two
mapped lakes exclude the intervening river. Their boundaries and the
channel derive from related N50 surveys, limiting independence.

Fusion reduced missed interior vertices in Oldevatnet from 4,406 in
the raw newer model to eight. At Vatn the raw newer model was marginally
closer to the surveyed shoreline. In the unchanged initial cameras,
median / p90 / maximum pixel distance to the annotated shoreline changed
from 3.04 / 9.75 / 23.01 to 3.35 / 8.49 / 21.71 at Vatn (57 points)
and from 1.12 / 3.35 / 5.32 to 1.12 / 3.92 / 8.14 at Olden (60).
The Olden skyline stayed at 1.12 / 2.06 / 4.03 (42). This mixed result
matters because photo alignment is sensitive to camera pose and lake
level as well as shoreline geometry.

### Residuals on steep ground

Run `python3 research/geology/verify.py --fetch` then
`python3 research/geology/verify.py` after rebuilding terrain.
The validation depends on NumPy, SciPy, tifffile and pyproj. Each
1024² check uses 1 m measurements, positive heights, 12 m exclusion
around edges and large outliers, and slopes over .04 after 4 m Gaussian
smoothing of the fused field. Both candidates use the same positions and
bilinear interpolation before the fictional coastline and game shift.
Both the fused input and the check are resamplings of Høydedata. These
measure downsampling residuals. Absolute survey accuracy remains unknown.

| Location | n | Source | Median abs m | p90 m | p99 m | RMS m |
| --- | ---: | --- | ---: | ---: | ---: | ---: |
| Vatn | 796035 | DTM 10 | 5.34 | 24.65 | 49.71 | 14.62 |
| Vatn | 796035 | Fused | 0.46 | 1.82 | 5.49 | 1.43 |
| Olden | 812608 | DTM 10 | 2.87 | 13.84 | 43.18 | 10.70 |
| Olden | 812608 | Fused | 0.55 | 3.04 | 9.58 | 2.41 |

| Grade bin, rise over run | .04–.25 | .25–.55 | .55–1 | 1–1.7 | 1.7–3 | >3 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Vatn RMS height m | .455 | .546 | .776 | 1.480 | 3.046 | 7.649 |
| Olden RMS height m | .656 | .618 | .624 | 1.660 | 2.931 | 7.486 |

Resampling the same 1 m data at 2.5, 5 and 10 m spacing then measuring
on the same mask gave RMS .346 / .723 / 1.379 m at Vatn and
.599 / 1.227 / 2.401 m at Olden. The standard deviation of the discrete
Laplacian at a 1 m blur radius is .104 vs .359 per metre for fused vs
1 m in Vatn, .166 vs .588 in Olden. At 16 m they converge to .0164 vs
.0169 and .0253 vs .0264. This sets a scale for the missing high-frequency
relief, strongest on steep faces and below 10 m.

### Cost of the terrain exchange

A host-only bake read 128² Float32 TIFF blocks directly into a 4096²
float grid. The two-pass lake finder uses byte masks and deferred edits.
Measured peak RSS of the fusion step was 196,072 / 195,948 KiB with
0.37 / 0.40 s CPU. Existing vertical quantisation adds at most .03125 m.
Disk bytes changed from 7,027,316 to 9,680,316 and from 6,291,263 to
8,955,329 after the channel step. Runtime geometry uses the same 32 MiB per grid on CPU and
32 MiB uploaded per base elevation layer, with the same base sampling
traffic. The transient decoder still holds one compressed asset plus
32 MiB of residuals and 32 MiB of output.

Build `make build/relief-load` and supply the two EFH files as arguments.
This uses the production decoder in alternating order with two warmups
and 20 cached reads per source. Reversing arguments in a second run gave
the ranges below on a shared Ryzen 7 7840HS, pinned to logical CPU 14.
These numbers include allocations and file reads, excluding deallocation
of the returned grid. Cache and allocator behaviour limit precision.

| Grid | CPU median ms | CPU p95 ms | Wall median ms | Wall p95 ms |
| --- | ---: | ---: | ---: | ---: |
| Fjord legacy | 67.7–71.5 | 70.7–74.7 | 74.0–79.5 | 77.4–92.9 |
| Fjord fused | 59.6–65.3 | 63.3–68.5 | 67.4–73.1 | 73.1–87.0 |
| Olden legacy | 72.0–78.2 | 82.4–89.7 | 80.5–82.8 | 119.4–169.8 |
| Olden fused | 61.9–71.0 | 66.2–74.3 | 71.4–72.5 | 83.2–145.0 |

On the shared RTX 4060 Laptop GPU, run the original renderer and original
materials with `build/cost 1920 1400 300`, swapping just Fjord terrain in
legacy / fused / fused / legacy order. Median GPU depth times spanned
.057–.060 ms legacy and .059–.060 ms fused. Median full frame spanned
.628–.662 and .648–.664 ms, with p95 1.269–1.600 and .984–1.072 ms,
p99 1.844–1.937 and 1.881–1.901 ms. This isolates terrain data only.
Scheduling variation exceeds the median shift. It does not predict
current total game performance.

## 3 · Why did the near snow patch disappear?

The shadowed 328 × 202 foreground sample at x 2, y 1070 had a snow
estimate of zero in every rendered terrain pixel. A change to colour or
exposure could never recover the missing deposit. The survey measured
26 July 2018, after much of the seasonal accumulation had already melted.
The photo's acquisition date is unknown.

### Seasonal evidence

A local instrumented Vulkan pass captured 3D terrain hits, macro normals,
view cosine, shape, fractional survey, shaded albedo and illumination on
the registered photo grid. Project the land hits to ETRS89 UTM 32N and
sample clear or mostly clear observations in 32VLP. This pilot used the
[Gascoin et al. normalized difference snow index estimate](https://www.mdpi.com/2072-4292/12/18/2904)
above 50% coverage with a green brightness check. The photo proxy
requires minimum sRGB above 187 and channel range below 42. The proxy
counts pale rock and misses snow in deep shade. The photos provide no
timing or absolute reflectance calibration.

| Fraction of projected terrain | Vatn snow patches | Vatn bare cliff | Vatn exposed bedrock | Olden northern snow face |
| --- | ---: | ---: | ---: | ---: |
| Photo white proxy | .122 | .023 | .004 | .177 |
| 2018-06-08 | .100 | .078 | .023 | .168 |
| 2018-07-01 | .000 | .028 | .004 | .098 |
| 2018-07-26 production baseline | .000 | .000 | .000 | .045 |
| 2020-06-25 | .346 | .153 | .147 | .349 |
| 2020-07-25 | .131 | .100 | .067 | .204 |
| 2021-07-02 | .000 | .015 | .000 | .091 |

The 8 June 2018 observation recovers both isolated deposits and broad
ice with the same year's measurements as the vegetation. It tends to
overstate snow in some narrow gullies. The projected patch overlap is
weak at close range. At 1,274 m mean height the foreground sheet is
small enough that sensor resolution, pose and melt phase all matter.
This scene is an early-summer approximation. The model uses both survey
regions without a per-view adjustment.

### Two dates at the same memory cost

Contains modified Copernicus Sentinel data (2018). Use
[Sentinel-2 L2A COGs](https://registry.opendata.aws/sentinel-2-l2a-cogs/)
under the [Copernicus Sentinel legal notice](https://dataspace.copernicus.eu/terms-and-conditions).
Products for the additional snow survey are
[S2B_32VLP_20180608_1_L2A](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2B_32VLP_20180608_1_L2A)
and [S2B_32VMP_20180608_1_L2A](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2B_32VMP_20180608_1_L2A).
Scene cloud cover metadata was 0.146% and 0.682%. The
[European FSC product](https://land.copernicus.eu/en/products/snow/fractional-snow-cover)
and [algorithm description](https://land.copernicus.eu/en/technical-library/algorithm-theoretical-basis-document-high-resolution-snow-products-europe/)
discuss the limits of optical fractional cover, snow obscured by trees
and terrain illumination. The [Theia snow work](https://essd.copernicus.org/articles/11/493/2019/)
also supports a brightness gate. These services motivate the estimator
below. No external classification map is loaded at runtime.

1. Reconstruct the 20 m B11 band at the 10 m B03 sample centres and
   merge the overlap between granules of the same acquisition. Compute
   the green and SWIR normalized difference. Estimate the local
   illumination from slope and overpass sun angle, using the same
   regularized cosine normalization as the later survey.
2. Water can produce a high snow index. Require land evidence from
   July near-infrared reflectance and sufficient June visible intensity.
   Use soft thresholds to reduce discontinuities near shadow edges.
3. At a mixed pixel, solve for the fractional change in visible
   reflectance between bare ground and a bright snow endmember. The
   0.82 green reference is an approximate exposure-normalized value.
   A contrast floor of .2 bounds noise when the July surface is itself
   bright. Mix this estimate at up to 35% weight with the Gascoin
   index curve to retain more of the native 10 m boundary. Preserve
   confident July cover as a floor. This assumes seasonal retreat,
   open terrain and no intervening snowfall or large glacial motion.
4. Quantize the resulting fraction to four bits in the existing survey.
   The original July-only bake still produced bit-identical files on
   both islands. The additional four sparse inputs cost 109.92 MB of
   network transfer once at build time. Two 4096² uint16 bands are
   retained for one region at a time in the offline bake. The game's
   descriptor count, read count, 10 m texture resolution and storage
   format are unchanged. Compressed survey bytes increased by 1,234,988
   in Fjord and 600,571 in Olden. Estimated snow area before the
   4-bit quantization rose from 56.76 to 185.53 km² and from 234.99
   to 302.30 km².

Run `tools/sentinel` and `research/geology/early` before rebuilding the
vegetation survey. Add `--check` to the latter for optional categorical
test inputs. Build `make build/seasonal-check` and run
`build/seasonal-check`. Spectral file hashes are checked on download.
The diagnostic compares 10 m sites over emergent terrain with
[Sen2Cor scene classes](https://sentiwiki.copernicus.eu/web/s2-processing)
4, 5, 6 and 11. Only 11 is treated as snow. The labels come from
the same sensor at 20 m. A negative NDSI occurred at 1,241,583 of
3,941,475 snow-labelled samples in Fjord and 751,998 of 4,358,004
in Olden, so this test measures classifier agreement. It cannot certify
true areal fractions.

| Region and classifier | Compared sites | IoU | Precision | Recall | Water labelled as snow |
| --- | ---: | ---: | ---: | ---: | ---: |
| Fjord July only | 11,053,165 | .144 | 1.000 | .144 | 61 / 392,101 |
| Fjord June index | 11,053,165 | .480 | .893 | .510 | 241,560 / 392,101 |
| Fjord paired | 11,053,165 | .498 | .998 | .499 | 256 / 392,101 |
| Olden July only | 10,575,566 | .564 | .999 | .565 | 1,283 / 135,499 |
| Olden June index | 10,575,566 | .716 | .972 | .731 | 90,492 / 135,499 |
| Olden paired | 10,575,566 | .729 | .999 | .730 | 1,342 / 135,499 |

At the 50% threshold, four-bit storage left class counts unchanged.
Many Olden water labels also had a high July estimate. The separate
geometric water test excludes the lake interior from land shading.

With the integrated cloud, survey and earlier material code frozen, the
Vatn foreground's luma standard deviation changed from 7.98 to 38.77
(photo 53.38). The Olden northern face went from 26.74 to 32.19
(photo 56.52). In the latter sample, 1 px luma RMS changed from 4.73
to 7.58 (photo 8.68), 4 px RMS from 4.07 to 6.34 (photo 10.72).
The ablation also shows a softness problem. At Vatn, the new patch
alone still has just 1.78 luma RMS at 1 px against the photo's 5.57.
The next step is subcell material and illumination response.
