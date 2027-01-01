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

## 4 · Mid-June snow persistence

The early survey reports snow and ice fraction on June 8. The ground response
uses the greenness, vegetation and brightness of July 26. A cohort of
10,240 m × 10,240 m blocks from each of the two regions supplies a third
observation on July 1. This is the `S2B_32VLP_20180701_1_L2A` granule, optical
bands 3 and 11 plus the scene classification. Contains modified Copernicus
Sentinel data (2018). Use `python3 research/geology/melt.py --fetch` after
the survey build, then `OPENBLAS_NUM_THREADS=1 python3 research/geology/melt.py`.
The script checks each downloaded range against a recorded digest.

The temperature dependence of snow ablation is well established for Norway.
[NVE's 2025 handbook](https://publikasjoner.nve.no/veileder/2025/veileder2025_01.pdf#page=124)
summarises observed degree-day factors. The [Jostedalsbreen mass balance
study](https://www.cambridge.org/core/journals/annals-of-glaciology/article/spatiotemporal-massbalance-variability-of-jostedalsbreen-ice-cap-norway-revealed-by-a-temperatureindex-model-using-bayesian-inference/4C21F1A7BAC0B833BAB3EF6FFE444E94)
shows why summer accumulation varies with elevation and local exposure.
The game models cover area, with no freestanding time series of water
mass, temperature history or avalanche transport.

The response is conditional on snow already present on June 8. Restrict to
terrain above 400 m, classified clear soil, vegetation or snow and a positive
June cover code. Fit the July 1 green and SWIR snow estimate as the early
fraction multiplied by a logistic survival probability. Its four predictors
are elevation, early cover, late NDVI and late brightness. Elevation clamps
outside 650–1600 m. Within the lower Fjord block the 800–900 m cohort averaged
.517 early snow and .079 on July 1. The 1200–1300 m cohort averaged .745 and
.470. Olden differs because glacier tongues keep bright ice at low elevations.
The late reflectance channels help identify this persistence.

| July 1 forecast | Fjord RMS | Olden RMS |
| --- | ---: | ---: |
| June 8 unchanged | .4788 | .1575 |
| Fit to the other region alone | .1915 | .1040 |
| Pooled and rounded as in shader | .1747 | .0987 |

There are 170,836 / 385,151 clear June snow samples respectively. The pooled
fit uses every fourteenth selected sample from Fjord and every twenty-eighth
from Olden, balancing two unequal sample counts. The aggregate row includes
training points. The other-region row omits them. The third date has a
related classifier and SWIR footprints are 20 m. These comparisons cannot
establish survey truth or the date of the reference photographs.
An [additional transfer check](../bankview/README.md) at Tafjord covered
454,953 qualifying samples. July 1 error changed from .4092 to .1832
and snow classification IoU from .5010 to .7398.

At runtime the material interpolates 23% of the way from June 8 toward July 1,
representing an assumed mid-June season. Terrain hollows, local deposit depth,
slope and northern aspect affect the position of the snow margin. The
perturbation tapers at both zero and full cover. Fractional coverage returns
as projected pixel size approaches 15 m. A damp, dark margin and steeper,
bluer surfaces on areas inferred to carry persistent ice distinguish thin
melt patches from thick snow. These represent visible reflectance only.
Blue ice identification is uncertain where pale rock and seasonal snow mix.
Snow does not displace terrain geometry. See the 2025 [analysis of biases in
snow spectra](https://tc.copernicus.org/articles/19/2315/2025/),
[2026 snow response study](https://www.mdpi.com/2072-4292/18/24/4350),
[2026 angular response study](https://www.mdpi.com/2072-4292/18/10/1619) and
[ice reflection model](https://www.sciencedirect.com/science/article/abs/pii/S0022407325003796).

## 5 · Rock, lichen and debris

The terrain is glacially sculpted metamorphic rock. The [fjord description](https://iugs-geoheritage.org/geoheritage_sites/fjords-of-norway/),
[regional glacial morphology](https://egqsj.copernicus.org/articles/68/165/2019/)
and [NGU mapping of joint sets](https://static.ngu.no/filearchive/235/2006_052.pdf)
inform the use of interlocking joints, more continuous bands and intermittent
fractures. This material approximates broad surface structure. It cannot
reconstruct the position of a particular local vein or fracture.

`research/geology/dip.py` compares directional roughness in two 1 m windows.
The statistic is the squared cosine between residual slope and the world
axis projected into the tangent plane. Isotropic residuals would yield
about .5. For Vatn above 800 m, 0.7 / 1.9 / 3.8 m bands peak at .617 / .631 /
.668 near a 310° axis and 80° dip. For the upper 1100 m mask, the peaks move
to .630 / .651 / .696 at 320° and 70°. Olden has much weaker directionality,
.526–.542. These are topographic statistics, with no direct field measurement
of dip. The common basis approximates the stronger signal. A spatially varying
geological fabric remains future work.

Build `make build/strata`, then run
`build/strata assets/strata.mat.zst assets/talus.mat.zst` to regenerate the two
original materials. Each contains a periodic 1024² level and ten mips. The
layers use wrapped angular Voronoi joints, tilted faces, darker minerals,
lighter veins and correlated displacement. The loose blocks use clipped
implicit planes, five octaves and inverse-square cumulative count. Compute
cosine-weighted sky visibility over eight azimuths and six ranges. Mips
average linear radiance before encoding a square-root ratio. Signed horizontal
slope perturbations occupy RG, response ratio B and relative height A.
This offline construction draws on [implicit rock scenery](https://perso.liris.cnrs.fr/apeytavi/website/publication/hal-04360946/)
and regional evidence on [talus](https://artsdatabanken.no/naturtyper/natur-i-norge/NIN-3.0-T-A-LV-FL-0-L-L08/beskrivelse)
and [Jostedalen slope variability](https://journals.sagepub.com/doi/10.1177/09596836241296068).

Two scales surround the main 177 m outcrop. The kilometre-scale layer
carries broad variation as small joints disappear. At the other extreme,
a 5.7 m field supplies mineral seams on exposed faces, and a 5.63 m
aggregate supplies chips between scree blocks. Loose pieces collect near
the angle of repose, in hollows, on high shelves and on beaches. Their
influence fades by 4 m per pixel. The near field uses the same licensed
22 m rock material, talus and strata as the original survey renderer.
At short range, the [grass scan](../regions/README.md) also supplies
blade-scale colour and slopes on exposed alpine vegetation.

A single sequence of overlapping phases crosses the repeat axes of the
177 m texture. Each new phase receives independent toroidal offsets, with
continuous cubic weights at span boundaries. L2 weighting helps preserve
variance in transition zones. The two other scales use one warped sample
per contributing face. Both the weight and energy of a projection approach
zero continuously before its sample is skipped. Material coordinates are
fixed in the world. The primary surface uses at most ten rock texture
requests at distance. Below 4 m per pixel it adds three for the 22 m field
and one for talus. Below 25 cm per pixel, it adds up to four more for
crystals and chips. Fine grass uses three taps and resolved snow uses one
more. Buried debris skips the full near rock path. The reflected surface
keeps the main rock phase and uses at most seven samples.

### Placement masks

For stone or shrub placement, `geologyPlacement` reads the same warp and
the two phases on the strongest projection. It uses no camera data. The
first output estimates snow cover and the second estimates the shelter
available to plants. Use the first to exclude snow even on a sheltered
site. Three lookups omit finer chips, the broad wall and contributions
of the other two projections. The margins are widened to express that
uncertainty.

A survey-wide random probe compared the estimate with a 3 cm surface
sample. Restrict to elevation above 60 m, macro normal Z above .65 and
canopy below .35. Among 52,452 Fjord and 35,496 Olden sites with initial
snow fraction .15–.85, agreement at threshold .5 changed from .840 to
.932 and .858 to .939. Plant agreement on snow-free sites with NDVI
.18–.76 rose from .701 to .838 and .713 to .848 respectively. This is
agreement with the material at the same point. It gives no independent
evidence of the presence of a specific rock or plant.

### Projecting a pixel onto a tilted face

For each material plane, approximate a camera pixel by an equal-area
circular cone. In a perspective camera the solid angle decreases with
the cube of the cosine to the optical axis. Its diameter thus scales by
that cosine to the power 3/2. Limit the correction near image corners.
Let N and V be the macro normal and the incident view direction in the
bedding frame, c = N⋅V, and let i be the coordinate omitted by one of
the three planar texture projections. Projecting an orthogonal ray
differential onto the terrain tangent plane gives the linear map
I − VNᵀ/c. On the material plane the two singular values have

- sum of squared lengths (1 − Vᵢ² + 2c NᵢVᵢ) / c²
- product of lengths |Nᵢ| / c

The mean of these two lengths follows from the square root of the first
expression plus twice the second, divided by two. This yields three mip
levels for the three texture planes. The former scalar mip used the same
filter for all three and leaned toward the largest diameter, obscuring
detail in glancing views. Very low cosines are bounded at .12. This
approximation does not integrate a full elliptical filter. It neglects
the Jacobian of the low-frequency warp. See [ray differentials](https://graphics.stanford.edu/papers/trd/),
[surface gradients](https://jcgt.org/published/0009/03/04/),
[variance-preserving tiling](https://jcgt.org/published/0011/03/05/paper-lowres.pdf),
[controlled deformation](https://onlinelibrary.wiley.com/doi/10.1111/cgf.70011)
and [filtering by local statistics exchange](https://onlinelibrary.wiley.com/doi/full/10.1111/cgf.70355).

### Melt hollows

Measurements of alpine [suncup growth over three seasons](https://tc.copernicus.org/articles/20/5653/2026/tc-20-5653-2026.html)
show centimetre-scale depths, substantial area variability and elongation
along prevailing wind under some conditions. A nominal 27 × 39 cm cell
covers 1,053 cm². Nine jittered sites form a soft minimum of parabolic
depressions in a warped local chart. The gradient perturbs the snow
normal. Darker deposits and the specular response vary inside each hollow.
The response fades with exposed blue ice and merges into average snow as
footprints approach 31 cm. The reference work measures a different alpine
site. Neither the spacing nor the weather phase is a measured Norwegian
suncup map.

### Reflectance and specularity

`research/geology/reflectance.py --fetch` acquires the optional blue band.
Sample exposed ground above 850 m with incidence and normal Z both over .4,
NDSI below .1 and valid near-infrared and SWIR. On the July survey, median
visible RGB reflectances for low-NDVI ground after slope normalisation are
(.1424, .1331, .1131) for Fjord and (.1516, .1432, .1227) for Olden.
These are 10 m spectral measurements. The effective colour of facets is
also affected by sky orientation, occlusion and illumination. Subpixel alpine
plant cover follows a linear/quadratic blend of the observed NDVI range.
The local deposit rank lets cracks shelter more plant cover. Weathered
lichen and green grass have distinct colour endpoints. See
[2026 mountain unmixing](https://www.sciencedirect.com/science/article/pii/S1569843226005686),
[UAV-assisted fractional coverage](https://www.mdpi.com/1424-8220/25/14/4506),
[2026 terrain correction](https://journals.plos.org/plosone/article?id=10.1371%2Fjournal.pone.0347784)
and the [Copernicus reflectance and albedo definitions](https://land.copernicus.eu/en/technical-library/algorithm-theoretical-basis-document-sentinel-2-global-mosaic-hr-albedo/%40%40download/file#page=10).

The shared specular function evaluates a correlated Smith-GGX lobe with
Schlick Fresnel, broadening with pixel size. A second lobe follows the
fine world-anchored mineral or crystal orientation and fades smoothly
as its support drops beneath the footprint. A single visibility factor
for the host facet is a performance approximation. This does not resolve
every crystal or integrate an explicit distribution of discrete flakes.
See [Filament's shading reference](https://github.com/google/filament/blob/main/docs_src/src_markdeep/Filament.md.html),
[real-time glints](https://cdrdv2-public.intel.com/781810/2306.05051.pdf#page=1),
[finite light glints](https://cg.cs.uni-bonn.de/publications/kneiphof-2024-real)
and [2025 image lighting](https://onlinelibrary.wiley.com/doi/10.1111/cgf.70175).

## 6 · Reproducible checks and cost

The original geological assets occupy 5,114,818 and 5,147,766 bytes on disk,
5,592,404 bytes each uncompressed on the GPU. SHA-256 values are
`a587fa02bea43a15bf6ef6258e4300b5930d4938e905e2d0c6fd1dd5805aeaa3` and
`eeacdce223199ae8edcb77f53d679ec29c4da8084ef65bf8ab9385192095e25d`.
The direct CPU bake used about 1.15 s of CPU and 34,300 KiB peak RSS.
The game loads the fields once with the existing mipmapped material loader.
There is no per-frame CPU synthesis or host readback.

Use `make build/geology` and `tools/validate build/geology` for the
Vulkan check. It evaluates 192 combinations of class, view cosine (.12,
.25, .5, .95) and pixel pitch (.03, .10, .30, 1, 2, 4, 5, 10 m) across
a 64² grid. Two moving samples and two overlapping 4×4 integration grids
share a quarter-pixel shift. Another layer checks correlation after one
material span. In all, 18,087,936 evaluations passed finite values,
hemisphere, unit normal and bounded albedo tests. The linear response
check combines .3 ambient with .7 projected direct and the specular term.
Mean bias was −.00080, RMS against 4×4 integration .03939 and RMS error
of the quarter-pixel difference .01696. At a 177 m shift on the plane
normal to the selected axis, absolute correlation reached .131 among
the 1 and 4 m probes. This test excludes the scene-dependent grass scan
and perspective camera. It cannot cover arbitrary silhouettes.

### Normal transfer

At each pitch, compare the RMS angle between material normal and macro
normal. The target uses [terrain residual measurements](../erosion/README.md).
The two-region slope study pooled approximately 670,000 cliff samples
and 2,046,000 shelf samples. At 1 m and 2 m the shader gives part of the
tilt budget to actual near-field relief. The range tests allow 30%
deviation from each nominal target for the selected individual planes.
Estimates below 1 m lack independent survey validation. The last two
columns include only the material term at view cosine .95.

| Pitch in m | Measured cliff | Measured shelf | Material cliff | Material shelf |
| ---: | ---: | ---: | ---: | ---: |
| 1 | 20.4° | 13.3° | 15.57° | 7.56° |
| 2 | 18.8° | 12.4° | 15.30° | 9.40° |
| 4 | 15.8° | 10.5° | 15.86° | 10.77° |
| 5 | 14.5° | 9.7° | 14.73° | 9.84° |
| 10 | 9.2° | 6.45° | 9.65° | 6.39° |

### Terrain shadows

The projected receiver uses the four signed height differences already
fetched by the solar shadow lookup. Differentiate their bilinear
interpolant, undo the solar shear, then project its gradient onto the
pixel through the terrain tangent. Taper each derivative through its own
grid boundary so changes of interpolation cell remain continuous. The
disc of radius r contributes variance r²/4, each unit box axis contributes
1/12. Add the projected variance to that of the finite sun and bound
support for pixels wider than one cell. This changes neither the stored
shadow representation nor the number of texture reads.

Ten views at three resolutions supplied shadow probes. The controls are
independently rendered subpixels at the same density. Include only fully
on-land pixels with fractional reference visibility or whose original
signed distance falls within the unconstrained projected penumbra
(d² ≤ r² + .34w² where w is the projected differential). The last column
reports the fraction of these samples with absolute error above .20.
The comparison covers the sampled height field and the existing solar
envelope. Occluders missing from that representation remain missing.

| Resolution | Subpixels | Edge sites | RMS prior → projected | Error above .20 |
| --- | ---: | ---: | ---: | ---: |
| 512 × 304 | 4 × 4 | 43,801 | .2092 → .1243 | 28.9% → 10.3% |
| 960 × 544 | 3 × 3 | 84,371 | .1924 → .1102 | 28.9% → 8.6% |
| 1920 × 1080 | 2 × 2 | 181,198 | .1783 → .1061 | 24.5% → 8.0% |

At 1080p the projected coverage bias was −.0042. A separate
[continuity check](../streaming/lab.cpp) evaluated 51,875 dry-land pairs
19.53 mm apart on opposite sides of sweep cells. The test used a fixed
3.8 m footprint, normal proportional to (.4, .1, .76) and view direction
proportional to (.8, .3, .2). Crossing RMS changed from .000532 to .000446.
Peak change was .0354 and no pair exceeded .05.

## 7 · Detail at low altitude

Build the optional instrument after the project Makefile and run it from
the project root. Add a directory argument to save the sixteen rendered
frames. Without that argument the instrument only reports the measurements.

```sh
make -f Makefile -f research/geology/detail.mk build/surface-detail
tools/validate build/surface-detail
```

The views use a 59° vertical field of view, automatic exposure and twelve
moving history frames at 120 Hz. Each ends ten metres above the bilinear
survey height. The renderer includes any enabled near-field displacement
in the image. Actual mesh clearance can therefore vary. Use the same
960 × 544 sensor and fixed lower crop for every site. Report the standard
deviation of display luma minus its Gaussian low-pass at σ = .84 pixels.
Higher values indicate greater high-frequency contrast and may also
indicate noise. The first pair isolates material and receiver changes on
a fixed renderer. The integrated column includes simultaneous work on
geometry, vegetation and optics.

| Paired regional means | Prior | Candidate | Integrated |
| --- | ---: | ---: | ---: |
| Bare cliff | 1.92 | 6.70 | 6.69 |
| Scree bench | 7.07 | 8.44 | 8.36 |
| Alpine moss | 3.99 | 5.66 | 5.68 |
| Turf | 4.44 | 5.72 | 5.64 |
| Snow edge | 4.11 | 5.40 | 5.50 |
| Firn | 1.19 | 1.69 | 1.68 |
| Ice wall | .39 | .52 | .52 |
| Mixed slope | 3.98 | 6.06 | 5.99 |

Across an eastward-looking 1280 × 786 flight probe, the luma contrast
of lit rock at roughly two pixels changed from 5.90 to 11.27. Shaded rock
changed from 1.11 to 1.40, and alpine vegetation from 4.97 to 9.84.
These values use √2 times the RMS difference of Gaussian filters at
σ = .84 and 1.68 pixels. Bypassing the former temporal resolve gave 5.91,
1.10 and 4.98 on the same masks. The original loss of texture in those
regions was already present before history filtering. Closed canopy,
airlight and the transition between sunlit and shaded slopes still affect
perceived contrast, especially through distant haze.

### Registered crop checks

The same controlled build at manual gain 12 and a single frame shows a
tradeoff against the three references. At Olden 6, 2 px luma RMS changed
from 5.3 to 7.0 against 9.2 in the photo. The 1 px component rose from
6.5 to 11.3 against 8.7. At Vatn 12 the directional ridge angle improved
from 19.7° to 16.6° against the observed 1.4°, but 1 px luma RMS rose
from 6.2 to 8.3 against 3.2. The rendered Vatn shoulder remains sharper
than the image. The Olden north face is brighter than photographed, and
some early snow remains misplaced. These results rule out a general
claim of optical matching. Camera response, illumination, snow state and
registration are additional sources of disagreement. The same material shader
runs at every camera pose.


### Timestamp results

These are isolated land-dispatch medians in milliseconds at 1920 × 1080
on an RTX 4060 Laptop. Both variants used the same projected receiver
filter, calibration survey, camera and terrain density. Each pass had
100 warmup frames and 420 samples. The moving flight uses the same path
as `build/cost 1920 420 100`. Each close probe moves in a 23 cm radius at
the selected site under clear sky. The scree probe uses the Fjord talus
site at (8971.32, −4103.99, 1192.94).

| Camera | Initial survey material | Current detail |
| --- | ---: | ---: |
| Flight | .5652 | .5765 |
| Close cliff | .4680 | .5540 |
| Firn | .4588 | .5990 |
| Alpine moss | .4874 | .6472 |
| Scree | .4813 | .5652 |

The additional near layers cost more than the broad flight rerender.
Other work shared the GPU. The prior run had heavy outliers and the
timings do not establish an overall frame-rate change. In particular,
small differences on the flight path are within load variation.
## Resolving an outcrop between survey vertices

See the [source notices](../../assets/SOURCES.md) for all terrain data.
The procedure follows the height and registration conventions in section 2.
Generate the `.base` inputs with the [road input step](../lanes/README.md)
and finalize the road pages first. The first reconstruction used seven
4 km squares. The current [bake and measurements](#continuous-support-at-the-lake-and-at-survey-joins)
extend those windows.
The script names each export and specifies southwest sample positions
relative to the centres above. A 2.5 m grid spacing says nothing about
the source point density, which varies considerably on cliffs.

A high residual at a rocky frame edge is not necessarily a rock. One
Vatn return was 852 m lower than bilinear interpolation of the same
survey at the four enclosing anchors. Reject those dropouts and their
neighbourhoods. Fade confidence over 70 m at export boundaries, near
water and developed ground, and where the coarse surveys disagree.
Subtract the 10 m interpolant of the fine survey before applying it
to the game's 10 m control net. Limit edge vertices to the interval
between their two ends. This keeps both adjacent cells inside their
original vertical bounds, even as the mesh collapses. It also clips
isolated spires and cannot represent an overhang.

| Site | Samples at full confidence, excluding anchors | p95 linear (m) | p95 reconstructed (m) |
| --- | ---: | ---: | ---: |
| oldwest | 1,885,555 | 2.29 | 0.70 |
| oldcap | 2,100,610 | 1.81 | 0.58 |
| oldice | 1,771,075 | 1.82 | 0.59 |
| steep | 1,426,037 | 2.16 | 0.69 |
| vatn | 1,867,139 | 1.23 | 0.44 |
| rime | 1,618,931 | 1.50 | 0.53 |
| geir | 926,902 | 2.54 | 0.77 |

These are absolute errors against the input raster on the uncollapsed
lattice. They measure reconstruction loss. The previous renderer also
had procedural relief, and the same raster is used in the fit. Each
group of 16 × 16 controls uses the existing sparse terrain page layout.
The first bake added 57,543 pages, 28.1 MiB resident and 13.4 MiB compressed.
Beyond these sites rendering and collision retain the procedural field.

### Continuous support at the lake and at survey joins

The first bake above treated the edges of export rectangles as missing
terrain. It also rejected low elevations irrespective of their distance
from water. At [the Sandnes gravel pit](https://knuseverk.no/anlegg/stryn/sandnes)
this erased most of the worked ground while retaining the higher banks.
Down the Oldedalen snow gully a 200 m gap between exports split one wall.

The new bake adds the pass, the north end of the valley and the west
bank. It applies the same island taper as `tools/coast.cpp` to the fine
survey before comparing datums. The western window otherwise differs
from the playable island by about 43 m vertically. In overlapping
windows the last registered source owns the shared vertices. Each
1.28 km output chunk reads 80 m extra support on all four sides. The
chunk and export edges therefore need no blending against a flat layer.

The new mask checks all four supporting vertices of each 10 m cell,
excluding water, ground below 1.5 m, large datum differences and moved
road anchors. Reserve every transport page. Feather over 25 m from
unsupported samples, including holes inside a survey. The same compact
lookup as the first bake serves terrain, reflections and collision.
The two regions now contain 73,215 relief pages, 35.75 MiB resident and
16.2 MiB compressed. No additional device buffers or per-frame passes.

```sh
make build/coast
python3 research/geology/outcrop.py --out assets
git show 118a3ce:assets/olden.crag.zst > .cache/relief/rock/old.crag.zst
python3 research/geology/lattice.py --previous .cache/relief/rock/old.crag.zst
```

The check uses the [same N50 archive as the plot generator](../plots/README.md).
It compares two reconstructions at dry non-anchor vertices outside
road pages against a separately requested 0.5 m grid sampled at 2.5 m.
Coverage counts nonzero confidence. Angular errors compare centred
differences of the two reconstructed height fields against this grid.
Both grids share source measurements, so these numbers quantify transfer
loss. They omit procedural erosion, view-dependent tessellation, overhangs
and surface shading.

| Window | Samples | Coverage before → after | p95 height error (m) | Median normal error (°) |
| --- | ---: | ---: | ---: | ---: |
| Sandnes | 10,831 | 21.25% → 96.00% | 1.68 → 0.94 | 6.20 → 3.17 |
| Brynestad | 7,860 | 0% → 95.39% | 1.61 → 0.82 | 6.96 → 2.87 |
| Shore | 668 | 0% → 91.62% | 1.55 → 1.06 | 7.80 → 4.24 |
| West | 1,027 | 0% → 58.52% | 0.98 → 0.87 | 6.19 → 5.02 |
| Gully bank | 31,908 | 34.62% → 99.09% | 4.22 → 2.15 | 6.36 → 3.33 |
